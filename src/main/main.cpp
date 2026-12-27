
#include <QFuture>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QTranslator>

#include <algorithm>
#include <iterator>
#include <malloc.h>
#include <memory>

#include <CLI/CLI.hpp>

#include "audioengine.hpp"
#include "configuration.hpp"
#include "livecache/provider.hpp"
#include "livecache/storage.hpp"
#include "filter.hpp" // MediaTransformsLI
#include "locallibrary.hpp"
#include "lyricsmanifest.hpp"
#include "playbackhistory.hpp"
#include "playerpresenter.hpp"
#include "playlistslist.hpp"
#include "playqueue.hpp"
#include "shortcutslist.hpp"
#include "songfactory.hpp"
#include "soundio/backends.hpp"
#include "windowgeometry.hpp"

#include "qmlproxies/locallibraryproxy.hpp"
#include "qmlproxies/lyricsmanifestproxy.hpp"
#include "qmlproxies/mediatransformsproxy.hpp"
#include "qmlproxies/playerpresenterproxy.hpp"
#include "qmlproxies/playqueueproxy.hpp"
#include "qmlproxies/shortcutslistproxy.hpp"
#include "qmlproxies/playlistslistproxy.hpp"
#include "qmlproxies/windowgeometryproxy.hpp"
#include "qmlproxies/playbackhistoryproxy.hpp"

#include "backendstrings.hpp"

#include "loghooks/ffmpeg/hook.hpp"
#include "loghooks/taglib/hook.hpp"

Q_LOGGING_CATEGORY(l_main, "app")

int
main (int argc, char ** argv)
{
    // main executable
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);   // big buffers always mmap, so free() returns them to the OS
    mallopt(M_ARENA_MAX, 16);

    QGuiApplication app(argc, argv);

    constexpr char name [] { PROJECT_NAME };
    constexpr QLatin1StringView name_qstr { PROJECT_NAME };

    QCoreApplication::setApplicationName( name_qstr );

    QLoggingCategory::setFilterRules(
        "coverprovider.debug=false\n"
        "taglib.debug=false\n"
        "ffmpeg.debug=false\n"
    );

    // log hooks
    ffmpeg_log::install();
    taglib_log::install();

    // whether to react to cover lightness
    bool disable_lightness_awareness = false;

    // zero ms from one lyric to another
    bool no_lyrics_transitions = false;

    // default target backend for soundio
    audio_backend backend { audio_backend::pulseaudio };

    // try to kick in as fast as possible
    QUrl first_track_source;

    // song paths listed as command line arguments
    QStringList arg_paths;

    {
        // short lived

        // cli options
        CLI::App cli { name };

        std::string audio_backend_str { "pulseaudio" };
        using map::audio_backends_list;

        cli.add_option(
            "-b,--audio-backend",
            audio_backend_str,
            complete_help_view.data()
        );
        cli.add_flag(
            "-l,--disable-light-awareness",
            disable_lightness_awareness,
            "Always keep the theater background at mid-brightness and \
                disable automatic light/dark keying."
        );
        cli.add_flag(
            "--no-lyrics-transitions",
            no_lyrics_transitions,
            "Lyrics advance instantly without transitions. Ideal to \
                manually create and edit .lrc files with greater \
                accuracy."
        );

        cli.allow_extras();


        using enum audio_backend;

        try {
            cli.parse(argc, argv);
        } catch (const CLI::ParseError &e) {
            return cli.exit(e);
        }

        backend = map::string_to_backend (audio_backend_str);

        // Add to the play queue any path that's readable by song_factory as a track
        if (cli.remaining().size() > 0) {

            // preempt first song with default settings
            // do not wait for metadata to be read
            first_track_source  = QUrl::fromUserInput(QString::fromStdString(cli.remaining()[0]));

            // morph std::vector<std::string> -> QStringList
            std::ranges::transform (cli.remaining(), std::back_inserter(arg_paths), &QString::fromStdString);
        }
    }

    /*
        composition root: instantiate each component separately, in order.
    */

    // boot ae to immediately load and play the first track when cli11 kicks in
    auto ae = std::make_shared<audio_engine_LI> (nullptr, backend);
    auto ae_firstload = QtFuture::makeReadyVoidFuture();
    if (!first_track_source.isEmpty()) {
        // a failed or superseded load ends cancelled: settle either way, the queue still has to start
        ae_firstload = ae->load(first_track_source).then(ae.get(), [&ae] () {
            ae->play();
        }).onCanceled([] {});
    }

    using configuration::managerLI;
    using covers::live::cover_storage_LI;

    auto cs = std::make_shared<cover_storage_LI>  ();
    auto cm = std::make_shared<managerLI>         (nullptr);
    auto ll = std::make_shared<LocalLibraryLI>    (nullptr, cm);
    auto wi = std::make_shared<WindowGeometryLI>  (nullptr, cm);
    auto sl = std::make_shared<ShortcutsListLI>   (nullptr, cm);
    auto pl = std::make_shared<PlaylistsListLI>   (nullptr, cm);
    auto pq = std::make_shared<PlayQueueLI>       (nullptr, cm, pl);
    auto ph = std::make_shared<PlaybackHistoryLI> (nullptr);
    auto pp = std::make_shared<PlayerPresenterLI> (nullptr, cm, ae, pq, wi, cs, ph);
    auto lm = std::make_shared<LyricsManifestLI>  (nullptr);
    auto mf = std::make_shared<MediaTransformsLI> ();

    pp->set_lightness_awareness_enabled(!disable_lightness_awareness);

    // queue -> presenter: the queue reports, the presenter decides what the engine does.
    // Bound before spawn_queue so its first signals already have a listener.
    QObject::connect(pq.get(), &PlayQueueLI::playhead_changed,
            pp.get(), &PlayerPresenterLI::handle_playhead_changed);

    QObject::connect(pq.get(), &PlayQueueLI::playhead_removed,
            pp.get(), &PlayerPresenterLI::handle_playhead_removed);

    QObject::connect(pq.get(), &PlayQueueLI::count_changed,
            pp.get(), &PlayerPresenterLI::handle_queue_count_changed);

    QObject::connect(pq.get(), &PlayQueueLI::repeat_changed,
            pp.get(), &PlayerPresenterLI::preload_next_track_whenever_possible);

    pq->spawn_queue(arg_paths)
        .then(&app, [ae_firstload] { return ae_firstload; }).unwrap() // waits without blocking
        .then(&app, [pq, pp] {
            return pq->item_count() > 0
                ? pp->switch_to_row(0)
                : QtFuture::makeReadyVoidFuture();
        }).unwrap()
        .then(&app, [pq, pp] {
            const int c = pq->item_count();
            qCDebug(l_main) << c << QLatin1StringView("track") + (c == 1 ? "" : "s") << "loaded from command line.";

            // no matter if a track was preempted or not
            pp->handle_track_changed();
        });

    // bind concrete<->concrete signals
    QObject::connect(ae.get(), &audio_engine_LI::track_changed,
            lm.get(), [&lm, &ae]() {
                lm->repopulate_with_lyrics_for_file(ae->current_track_source().toLocalFile());
            });

    QObject::connect(ae.get(), &audio_engine_LI::track_changed,
            pp.get(), &PlayerPresenterLI::handle_track_changed);

    QObject::connect(ae.get(), &audio_engine_LI::playback_state_changed,
            pp.get(), &PlayerPresenterLI::playback_state_changed);

    QObject::connect(ae.get(), &audio_engine_LI::seek_finished,
            pp.get(), &PlayerPresenterLI::seek_finished);

    QObject::connect(ae.get(), &audio_engine_LI::volume_changed,
            pp.get(), &PlayerPresenterLI::volume_changed);

    QObject::connect(ae.get(), &audio_engine_LI::relative_seek_before_zero_performed,
            pp.get(), &PlayerPresenterLI::handle_relative_seek_before_zero);

    QObject::connect(ae.get(), &audio_engine_LI::ab_boundary_crossed,
            pp.get(), &PlayerPresenterLI::handle_ab_boundary_crossed);

    QObject::connect(ae.get(), &audio_engine_LI::tape_ran_out,
            pp.get(), &PlayerPresenterLI::handle_tape_ran_out);

    // read user's music directories, and load the music library as a whole
    ll->refresh();

    // load shortcuts and user-defined playlists to display
    sl->read_conf_and_load();
    pl->refresh();/*.then(&app, [&pl]() {
        debug::dump_list_model(l_main(), *pl, "PlaylistsList", true);
    });*/

    // invoke the track_changed handlers if needed
    lm->repopulate_with_lyrics_for_file(ae->current_track_source().toLocalFile());

    ph->boot();

    // initialize QML proxies
    LyricsManifestProxy   ::inject(lm);
    LocalLibraryProxy     ::inject(ll);
    PlayerPresenterProxy  ::inject(pp);
    PlayQueueProxy        ::inject(pq);
    ShortcutsListProxy    ::inject(sl);
    PlaylistsListProxy    ::inject(pl);
    MediaTransformsProxy  ::inject(mf);
    WindowGeometryProxy   ::inject(wi);
    PlaybackHistoryProxy  ::inject(ph);

    LyricsManifestProxy   ::setNoLyricsTransitions(no_lyrics_transitions);

    QTranslator translator;
    if (translator.load(QLocale::system(), name_qstr, "_", ":/i18n")) {
        QCoreApplication::installTranslator(&translator);
    }

    // create base engine
    QQmlApplicationEngine engine;

    /*
        Give the QML engine its own proxy instance allocating a secondary wrapper.
        It will safely invoke 'delete' on this proxy without corrupting the heap
        or interfering with the 'covers' shared_ptr used by the C++ models.
        cover_providerLI is fine here because the engine only care about resolving image://covers...
        and doing this does not break DIP linking in CMakeLists.txt

        QQmlEngine will take ownership of this proxy, and upon program teardown,
        will invoke 'delete' on it.
    */
    engine.addImageProvider("covers", new covers::live::cover_provider(cs));

    // load the root qml module
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app, []() {
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );
    engine.loadFromModule("Player.App", "Main");

    if (engine.rootObjects().isEmpty()) {
        cs->teardown();
        song_factory::teardown();
        ae->teardown();
        return -1;
    }

    const int exitcode = app.exec();
    cs->teardown();
    song_factory::teardown();
    ae->teardown();
    return exitcode;
}

import QtQuick

Item {
    id: root

    // Bidirectional public interface for free chaining and reorder
    property var   source: null  // input item: Item, ShaderEffectSource or variants
    property alias outputSource: _outputSource

    // Parámetros de personalización del grano
    // Grain customization
    property real  intensity: 0.04       // noise strength
    property int   seedSize:  64         // seed noise texture dimensions

    // Blue noise instead of white: the seed becomes the build-time blue noise texture
    // (see blue_noise_texture() in cmake/BlueNoise.cmake), tiled/cropped to seedSize
    // with a random symmetry per tile. Intensity only scales it, which keeps its spectrum.
    property bool  blue: false
    property url   blueSource: "qrc:/bluenoise/background_noise.png"

    // the seed is frozen (live: false), so anything that changes it must re-render it
    onBlueChanged:     _noiseTextureProvider.scheduleUpdate()
    onSeedSizeChanged: _noiseTextureProvider.scheduleUpdate()

    // Immediate proxy to force the input to be treated strictly as a texture
    ShaderEffectSource {
        id: _proxySource
        sourceItem: root.source
        hideSource: true
        visible: false
        width: root.width
        height: root.height
        format: ShaderEffectSource.RGBA16F
    }

    // Blue noise tile, loaded only on demand (Qt's pixmap cache shares it between instances)
    Image {
        id: _blueImage
        source: root.blue ? root.blueSource : ""
        visible: false

        onStatusChanged: if (status === Image.Ready) _noiseTextureProvider.scheduleUpdate()
    }

    // Generate the seed on GPU
    ShaderEffect {
        id: _seedEffect
        width: root.seedSize
        height: root.seedSize
        visible: false

        property real seedTime: Math.random() * 100.0 // unique random seed by instance
        property var  blueTexture: _blueImage

        fragmentShader: root.blue ? "qrc:/shaders/noise_seed_blue.frag.qsb"
                                  : "qrc:/shaders/noise_seed.frag.qsb"
    }

    // Seed storage: Optimal frozen single channel R8 format
    ShaderEffectSource {
        id: _noiseTextureProvider
        sourceItem: _seedEffect
        width: root.seedSize
        height: root.seedSize
        textureSize: Qt.size(root.seedSize, root.seedSize) // exactly seedSize texels, whatever the devicePixelRatio
        hideSource: false
        live: false                         // render once and freeze                   // render once and freeze
        wrapMode: ShaderEffectSource.Repeat // allows for infinite repeat without breaking borders
        format: ShaderEffectSource.Alpha    // reduce memory usage to 1/4
        visible: false
    }

    // GPU effect processing
    ShaderEffect {
        id: _effect
        anchors.fill: parent
        visible: false

        // uniforms linked to the 'buf' block of the shader
        property size  nSize:     Qt.size(root.seedSize, root.seedSize)
        property real  intensity: root.intensity
        property real  cellSeed:  Math.random() * 1000.0 // reroll tile transforms per instance
        property int   blue:      root.blue ? 1 : 0

        // texture injection to the corresponding bindings
        property var sourceTexture: _proxySource
        property var noiseTexture: _noiseTextureProvider

        fragmentShader: "qrc:/shaders/noise.frag.qsb"
    }

    // output node exposed to the interface
    ShaderEffectSource {
        id: _outputSource
        sourceItem: _effect
        width:  root.width
        height: root.height
        hideSource: true
        live: true
    }
}

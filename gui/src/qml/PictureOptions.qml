import QtQuick

import org.streetpea.chiaking

// The options of the picture that are not in the first page of the menu, as lists for
// controls/OptionRows.qml. Each one has the name of its property in Chiaki.settings (key) and is
// one of these: a choice (names), a yes or no (toggle), a number (from, to, step) or a number to
// pick from a list (steps). initial is its default, and shown tells whether it applies now.
QtObject {
    id: options

    enum GamutMappingFunction {
        Clip,
        Perceptual,
        SoftClip,
        Relative,
        Saturation,
        Absolute,
        Desaturate,
        Darken,
        Highlight,
        Linear
    }
    enum ToneMappingFunction {
        Clip,
        Spline,
        St209440,
        St209410,
        Bt2390,
        Bt2446a,
        Reinhard,
        Mobius,
        Hable,
        Gamma,
        Linear,
        LinearLight
    }

    readonly property var settings: Chiaki.settings
    readonly property bool deinterlace: settings.placeboDeinterlaceEnabled
    readonly property bool deband: settings.placeboDebandEnabled
    readonly property bool debandCustom: deband && settings.placeboDebandPreset === 0
    readonly property bool sigmoid: settings.placeboSigmoidEnabled
    readonly property bool sigmoidCustom: sigmoid && settings.placeboSigmoidPreset === 0
    readonly property bool adjust: settings.placeboColorAdjustmentEnabled
    readonly property bool adjustCustom: adjust && settings.placeboColorAdjustmentPreset === 0
    readonly property bool peak: settings.placeboPeakDetectionEnabled
    readonly property bool peakCustom: peak && settings.placeboPeakDetectionPreset === 0
    readonly property bool mapping: settings.placeboColorMappingEnabled
    readonly property bool mappingCustom: mapping && settings.placeboColorMappingPreset === 0

    // The page of the color mapping opens from the one of the renderer
    signal colorMappingRequested()

    function gamutIs(...functions) {
        return functions.includes(settings.placeboGamutMappingFunction);
    }

    function toneIs(...functions) {
        return functions.includes(settings.placeboToneMappingFunction);
    }

    function numbers(first, values) {
        return first.concat(values.map((value) => ({ value: value })));
    }

    function displayToAutomatic() {
        for (const option of display) {
            if (option.key)
                settings[option.key] = 0;
        }
    }

    readonly property var display: [
        { name: qsTr("Peak brightness"), key: "displayTargetPeak", initial: 0, unit: qsTr("nits"),
          steps: numbers([{ value: 0, name: qsTr("Automatic") }],
                         [80, 100, 150, 200, 250, 300, 350, 400, 450, 500, 600, 700, 800, 900, 1000, 1200, 1500, 2000, 3000, 4000, 6000, 10000]),
          help: qsTr("The brightest your display gets with HDR. Without HDR leave it in automatic, or the picture gets darker.") },
        { name: qsTr("Contrast"), key: "displayTargetContrast", initial: 0,
          steps: numbers([{ value: 0, name: qsTr("Automatic") }, { value: -1, name: qsTr("Infinite (OLED)") }],
                         [500, 800, 1000, 1200, 1500, 2000, 3000, 5000, 10000, 50000, 100000, 1000000]),
          unit: ": 1",
          help: qsTr("How many times brighter than its black the white of your display is.") },
        { title: qsTr("Color space of the display") },
        { name: qsTr("Primaries"), key: "displayTargetPrim", initial: 0,
          names: [qsTr("Automatic"), "BT.601 NTSC", "BT.601 PAL", "BT.709", "BT.470 M", "EBU 3213-E", "BT.2020", "Apple RGB", "Adobe RGB", "ProPhoto RGB", "CIE 1931 RGB", "DCI-P3", "Display P3", "V-Gamut", "S-Gamut", qsTr("Film"), "ACES AP0", "ACES AP1"],
          help: qsTr("Leave it in automatic unless the colors look wrong.") },
        { name: qsTr("Brightness curve"), key: "displayTargetTrc", initial: 0,
          names: [qsTr("Automatic"), "BT.1886", "sRGB", qsTr("Linear"), "Gamma 1.8", "Gamma 2.0", "Gamma 2.2", "Gamma 2.4", "Gamma 2.6", "Gamma 2.8", "ProPhoto RGB", "DCI", "PQ (HDR)", "HLG (HDR)", "V-Log (HDR)", "S-Log1 (HDR)", "S-Log2 (HDR)"],
          help: qsTr("Leave it in automatic: a wrong one makes the picture too dark or too white.") },
        { name: qsTr("Everything automatic"), run: () => options.displayToAutomatic() }
    ]

    readonly property var renderer: [
        { title: qsTr("Scaling") },
        { name: qsTr("Upscaler"), key: "placeboUpscaler", initial: 8,
          names: [qsTr("Custom"), qsTr("Nearest"), qsTr("Bilinear"), qsTr("Oversample"), qsTr("Bicubic"), qsTr("Gaussian"), qsTr("Catmull Rom"), qsTr("Lanczos"), qsTr("EwaLanczos"), qsTr("EwaLanczosSharp"), qsTr("EwaLanczosSharpest"), qsTr("FSR"), qsTr("FSRCNNX x2 8-0-4-1"), qsTr("FSRCNNX x2 16-0-4-1"), qsTr("MWSR"), qsTr("SGSR 1"), qsTr("Automatic"), qsTr("VeloxSR")] },
        { name: qsTr("Plane upscaler"), key: "placeboPlaneUpscaler", initial: 0,
          names: [qsTr("Chosen Upscaler"), qsTr("Nearest"), qsTr("Bilinear"), qsTr("Oversample"), qsTr("Bicubic"), qsTr("Gaussian"), qsTr("Catmull Rom"), qsTr("Lanczos"), qsTr("EwaLanczos"), qsTr("EwaLanczosSharp"), qsTr("EwaLanczosSharpest")] },
        { name: qsTr("Downscaler"), key: "placeboDownscaler", initial: 2,
          names: [qsTr("Custom"), qsTr("Box"), qsTr("Hermite"), qsTr("Bilinear"), qsTr("Bicubic"), qsTr("Gaussian"), qsTr("Catmull Rom"), qsTr("Mitchell"), qsTr("Lanczos")] },
        { name: qsTr("Plane downscaler"), key: "placeboPlaneDownscaler", initial: 0,
          names: [qsTr("Chosen Downscaler"), qsTr("Box"), qsTr("Hermite"), qsTr("Bilinear"), qsTr("Bicubic"), qsTr("Gaussian"), qsTr("Catmull Rom"), qsTr("Mitchell"), qsTr("Lanczos")] },
        { name: qsTr("Anti-ringing strength"), key: "placeboAntiringingStrength", initial: 0, from: 0, to: 1, step: 0.01 },
        { title: qsTr("Deinterlace") },
        { name: qsTr("Deinterlace"), key: "placeboDeinterlaceEnabled", toggle: true, initial: false },
        { name: qsTr("Preset"), key: "placeboDeinterlacePreset", initial: 0,
          names: [qsTr("Default")],
          shown: () => options.deinterlace },
        { name: qsTr("Algorithm"), key: "placeboDeinterlaceAlgorithm", initial: 2,
          names: [qsTr("Weave"), qsTr("Bob"), qsTr("Yadif"), qsTr("Bwdif")],
          shown: () => options.deinterlace },
        { name: qsTr("Skip spatial check"), key: "placeboDeinterlaceSkipSpatial", toggle: true, initial: false,
          shown: () => options.deinterlace },
        { title: qsTr("Debanding") },
        { name: qsTr("Debanding"), key: "placeboDebandEnabled", toggle: true, initial: true },
        { name: qsTr("Preset"), key: "placeboDebandPreset", initial: 0,
          names: [qsTr("Custom"), qsTr("Default")],
          shown: () => options.deband },
        { name: qsTr("Iterations"), key: "placeboDebandIterations", initial: 1, from: 0, to: 16, step: 1,
          shown: () => options.debandCustom },
        { name: qsTr("Threshold"), key: "placeboDebandThreshold", initial: 3, from: 0, to: 1000, step: 0.1,
          shown: () => options.debandCustom },
        { name: qsTr("Radius"), key: "placeboDebandRadius", initial: 16, from: 0, to: 1000, step: 0.1,
          shown: () => options.debandCustom },
        { name: qsTr("Grain"), key: "placeboDebandGrain", initial: 4, from: 0, to: 1000, step: 0.1,
          shown: () => options.debandCustom },
        { title: qsTr("Sigmoidization") },
        { name: qsTr("Sigmoidization"), key: "placeboSigmoidEnabled", toggle: true, initial: true },
        { name: qsTr("Preset"), key: "placeboSigmoidPreset", initial: 0,
          names: [qsTr("Custom"), qsTr("Default")],
          shown: () => options.sigmoid },
        { name: qsTr("Center"), key: "placeboSigmoidCenter", initial: 0.75, from: 0, to: 1, step: 0.01,
          shown: () => options.sigmoidCustom },
        { name: qsTr("Slope"), key: "placeboSigmoidSlope", initial: 6.5, from: 1, to: 20, step: 0.1,
          shown: () => options.sigmoidCustom },
        { title: qsTr("Color") },
        { name: qsTr("Adjust colors"), key: "placeboColorAdjustmentEnabled", toggle: true, initial: true },
        { name: qsTr("Preset"), key: "placeboColorAdjustmentPreset", initial: 0,
          names: [qsTr("Custom"), qsTr("Neutral")],
          shown: () => options.adjust },
        { name: qsTr("Brightness"), key: "placeboColorAdjustmentBrightness", initial: 0, from: -1, to: 1, step: 0.01,
          shown: () => options.adjustCustom },
        { name: qsTr("Contrast"), key: "placeboColorAdjustmentContrast", initial: 1, from: 0, to: 100, step: 0.1,
          shown: () => options.adjustCustom },
        { name: qsTr("Saturation"), key: "placeboColorAdjustmentSaturation", initial: 1, from: 0, to: 100, step: 0.1,
          shown: () => options.adjustCustom },
        { name: qsTr("Hue"), key: "placeboColorAdjustmentHue", initial: 0, from: 0, to: 6.28, step: 0.01,
          shown: () => options.adjustCustom },
        { name: qsTr("Gamma"), key: "placeboColorAdjustmentGamma", initial: 1, from: 0, to: 100, step: 0.1,
          shown: () => options.adjustCustom },
        { name: qsTr("Temperature"), key: "placeboColorAdjustmentTemperature", initial: 0, from: -1.143, to: 5.286, step: 0.001,
          shown: () => options.adjustCustom },
        { title: qsTr("HDR peak detection") },
        { name: qsTr("Detect the peak"), key: "placeboPeakDetectionEnabled", toggle: true, initial: true },
        { name: qsTr("Preset"), key: "placeboPeakDetectionPreset", initial: 2,
          names: [qsTr("Custom"), qsTr("Default"), qsTr("High Quality")],
          shown: () => options.peak },
        { name: qsTr("Peak smoothing period"), key: "placeboPeakDetectionPeakSmoothingPeriod", initial: 20, from: 0, to: 1000, step: 0.1,
          shown: () => options.peakCustom },
        { name: qsTr("Scene threshold low"), key: "placeboPeakDetectionSceneThresholdLow", initial: 1, from: 0, to: 100, step: 0.1,
          shown: () => options.peakCustom },
        { name: qsTr("Scene threshold high"), key: "placeboPeakDetectionSceneThresholdHigh", initial: 3, from: 0, to: 100, step: 0.1,
          shown: () => options.peakCustom },
        { name: qsTr("Peak percentile"), key: "placeboPeakDetectionPeakPercentile", initial: 99.995, from: 0, to: 100, step: 0.001,
          shown: () => options.peakCustom },
        { name: qsTr("Black cutoff"), key: "placeboPeakDetectionBlackCutoff", initial: 1, from: 0, to: 100, step: 0.1,
          shown: () => options.peakCustom },
        { name: qsTr("Allow a delayed peak"), key: "placeboPeakDetectionAllowDelayedPeak", toggle: true, initial: false,
          shown: () => options.peakCustom },
        { title: qsTr("Color mapping") },
        { name: qsTr("Use these settings"), key: "placeboColorMappingEnabled", toggle: true, initial: true },
        { name: qsTr("Preset"), key: "placeboColorMappingPreset", initial: 2,
          names: [qsTr("Custom"), qsTr("Default"), qsTr("High Quality")],
          shown: () => options.mapping },
        { name: qsTr("Color mapping details"), run: () => options.colorMappingRequested(),
          shown: () => options.mappingCustom }
    ]

    readonly property var colorMapping: [
        { title: qsTr("Gamut mapping") },
        { name: qsTr("Gamut mapping function"), key: "placeboGamutMappingFunction", initial: 1,
          names: [qsTr("Clip"), qsTr("Perceptual"), qsTr("Soft Clip"), qsTr("Relative"), qsTr("Saturation"), qsTr("Absolute"), qsTr("Desaturate"), qsTr("Darken"), qsTr("Highlight"), qsTr("Linear")] },
        { name: qsTr("Perceptual deadzone"), key: "placeboGamutMappingPerceptualDeadzone", initial: 0.3, from: 0, to: 1, step: 0.01,
          shown: () => options.gamutIs(PictureOptions.GamutMappingFunction.Perceptual) },
        { name: qsTr("Perceptual strength"), key: "placeboGamutMappingPerceptualStrength", initial: 0.8, from: 0, to: 1, step: 0.01,
          shown: () => options.gamutIs(PictureOptions.GamutMappingFunction.Perceptual) },
        { name: qsTr("Colorimetric gamma"), key: "placeboGamutMappingColorimetricGamma", initial: 1.8, from: 0, to: 10, step: 0.01,
          shown: () => options.gamutIs(PictureOptions.GamutMappingFunction.Relative, PictureOptions.GamutMappingFunction.Absolute, PictureOptions.GamutMappingFunction.Darken) },
        { name: qsTr("Soft clip knee"), key: "placeboGamutMappingSoftClipKnee", initial: 0.7, from: 0, to: 1, step: 0.01,
          shown: () => options.gamutIs(PictureOptions.GamutMappingFunction.Perceptual, PictureOptions.GamutMappingFunction.SoftClip) },
        { name: qsTr("Soft clip desaturation"), key: "placeboGamutMappingSoftClipDesat", initial: 0.35, from: 0, to: 1, step: 0.01,
          shown: () => options.gamutIs(PictureOptions.GamutMappingFunction.SoftClip) },
        { name: qsTr("LUT 3D size I"), key: "placeboGamutMappingLut3dSizeI", initial: 48, from: 0, to: 1024, step: 1 },
        { name: qsTr("LUT 3D size C"), key: "placeboGamutMappingLut3dSizeC", initial: 32, from: 0, to: 1024, step: 1 },
        { name: qsTr("LUT 3D size h"), key: "placeboGamutMappingLut3dSizeH", initial: 256, from: 0, to: 1024, step: 1 },
        { name: qsTr("Tricubic LUT"), key: "placeboGamutMappingLut3dTricubicEnabled", toggle: true, initial: false },
        { name: qsTr("Gamut expansion"), key: "placeboGamutMappingGamutExpansionEnabled", toggle: true, initial: false },
        { title: qsTr("Tone mapping") },
        { name: qsTr("Tone-mapping function"), key: "placeboToneMappingFunction", initial: 1,
          names: [qsTr("Clip"), qsTr("Spline"), qsTr("St2094-40"), qsTr("St-2094-10"), qsTr("Bt2390"), qsTr("Bt2446a"), qsTr("Reinhard"), qsTr("Mobius"), qsTr("Hable"), qsTr("Gamma"), qsTr("Linear"), qsTr("Linear Light")] },
        { name: qsTr("Knee adaptation"), key: "placeboToneMappingKneeAdaptation", initial: 0.4, from: 0, to: 1, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline, PictureOptions.ToneMappingFunction.St209440, PictureOptions.ToneMappingFunction.St209410) },
        { name: qsTr("Knee minimum"), key: "placeboToneMappingKneeMinimum", initial: 0.1, from: 0, to: 0.5, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline, PictureOptions.ToneMappingFunction.St209440, PictureOptions.ToneMappingFunction.St209410) },
        { name: qsTr("Knee maximum"), key: "placeboToneMappingKneeMaximum", initial: 0.8, from: 0.5, to: 1, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline, PictureOptions.ToneMappingFunction.St209440, PictureOptions.ToneMappingFunction.St209410) },
        { name: qsTr("Knee default"), key: "placeboToneMappingKneeDefault", initial: 0.4, from: 0, to: 1, step: 0.01 },
        { name: qsTr("Knee offset"), key: "placeboToneMappingKneeOffset", initial: 1, from: 0.5, to: 2, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Bt2390) },
        { name: qsTr("Slope tuning"), key: "placeboToneMappingSlopeTuning", initial: 1.5, from: 0, to: 10, step: 0.1,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline) },
        { name: qsTr("Slope offset"), key: "placeboToneMappingSlopeOffset", initial: 0.2, from: 0, to: 1, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline) },
        { name: qsTr("Spline contrast"), key: "placeboToneMappingSplineContrast", initial: 0.5, from: 0, to: 1.5, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Spline) },
        { name: qsTr("Reinhard contrast"), key: "placeboToneMappingReinhardContrast", initial: 0.5, from: 0, to: 1, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Reinhard) },
        { name: qsTr("Linear knee"), key: "placeboToneMappingLinearKnee", initial: 0.3, from: 0, to: 1, step: 0.01,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Mobius, PictureOptions.ToneMappingFunction.Gamma) },
        { name: qsTr("Exposure"), key: "placeboToneMappingExposure", initial: 1, from: 0, to: 10, step: 0.1,
          shown: () => options.toneIs(PictureOptions.ToneMappingFunction.Linear, PictureOptions.ToneMappingFunction.LinearLight) },
        { name: qsTr("Inverse tone-mapping"), key: "placeboToneMappingInverseToneMappingEnabled", toggle: true, initial: false },
        { name: qsTr("Tone-mapping metadata"), key: "placeboToneMappingMetadata", initial: 0,
          names: [qsTr("Any"), qsTr("None"), qsTr("HDR10"), qsTr("HDR10 Plus"), qsTr("Cie_y")] },
        { name: qsTr("Tone LUT size"), key: "placeboToneMappingToneLutSize", initial: 256, from: 0, to: 4096, step: 1 },
        { name: qsTr("Contrast recovery"), key: "placeboToneMappingContrastRecovery", initial: 0.3, from: 0, to: 2, step: 0.01 },
        { name: qsTr("Contrast smoothness"), key: "placeboToneMappingContrastSmoothness", initial: 3.5, from: 1, to: 32, step: 0.1 }
    ]
}

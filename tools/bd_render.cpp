// Command-line renderer for presets, handy for checks and build scripts.
//
//   bd-render <preset.json> <output-stem> [options]
//     Writes <stem>.png: the preset's sprite sheet (all frames).
//   bd-render <preset.json> <output-folder> --batch "Play;Options;Quit" [options]
//     Writes one sprite sheet per label, all with the same frame size.
//
// Options: --scale N (1-4), --layout horizontal|vertical|grid, --columns N,
//          --frames N (turns animation on), --text "Label",
//          --scales 1,2 (one sheet per scale: stem.png, stem@2x.png),
//          --svg (a vector stem.svg instead of PNGs)
#include "core/SpriteSheet.h"
#include "core/SvgExport.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <cstdio>

namespace {

bool write(const bd::SpriteSheet& sheet, const QString& stem)
{
    if (!sheet.image.save(stem + ".png")) {
        std::fprintf(stderr, "Cannot write %s.png\n", qPrintable(stem));
        return false;
    }
    std::printf("%s.png  (%dx%d, %d frames)\n", qPrintable(stem), sheet.image.width(), sheet.image.height(),
                sheet.meta.value("frameCount").toInt());
    return true;
}

} // namespace

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("preset", "Preset JSON file");
    parser.addPositionalArgument("output", "Output file stem, or folder with --batch");
    QCommandLineOption scaleOpt("scale", "Pixel scale 1-4.", "N", "1");
    QCommandLineOption layoutOpt("layout", "horizontal, vertical or grid.", "name", "horizontal");
    QCommandLineOption colsOpt("columns", "Grid columns (0 = automatic).", "N", "0");
    QCommandLineOption framesOpt("frames", "Animate with N frames.", "N");
    QCommandLineOption textOpt("text", "Override the label.", "text");
    QCommandLineOption batchOpt("batch", "Semicolon-separated labels: one sprite sheet each.", "labels");
    QCommandLineOption scalesOpt("scales", "Comma-separated scales, e.g. 1,2.", "list");
    QCommandLineOption svgOpt("svg", "Write a vector .svg sheet instead of PNGs.");
    parser.addOptions({scaleOpt, layoutOpt, colsOpt, framesOpt, textOpt, batchOpt, scalesOpt, svgOpt});
    parser.process(app);

    const QStringList pos = parser.positionalArguments();
    if (pos.size() != 2)
        parser.showHelp(1);

    bd::Design design;
    QString err;
    if (!bd::Design::loadFromFile(pos[0], &design, &err)) {
        std::fprintf(stderr, "Cannot load %s: %s\n", qPrintable(pos[0]), qPrintable(err));
        return 1;
    }
    if (parser.isSet(framesOpt)) {
        design.animation.enabled = true;
        design.animation.frames = parser.value(framesOpt).toInt();
    }

    bd::SheetOptions o;
    o.scale = std::clamp(parser.value(scaleOpt).toDouble(), 1.0, 4.0);
    const QString layout = parser.value(layoutOpt);
    o.layout = layout == "vertical" ? bd::SheetLayout::Vertical
             : layout == "grid"     ? bd::SheetLayout::Grid
                                    : bd::SheetLayout::Horizontal;
    o.columns = parser.value(colsOpt).toInt();

    QList<int> scales;
    if (parser.isSet(scalesOpt)) {
        for (const QString& k : parser.value(scalesOpt).split(',', Qt::SkipEmptyParts))
            scales << std::clamp(k.toInt(), 1, 4);
    } else {
        scales << int(o.scale);
    }

    // Each entry: label (null = the preset's own) and output stem.
    QList<std::pair<QString, QString>> jobs;
    QString dir = QFileInfo(pos[1]).absolutePath();
    if (parser.isSet(batchOpt)) {
        const QStringList labels = parser.value(batchOpt).split(';', Qt::SkipEmptyParts);
        o.frameSize = bd::largestFrame(design, labels);
        dir = QFileInfo(pos[1] + "/x").absolutePath();
        for (const QString& label : labels)
            jobs.append({label, pos[1] + "/" + bd::fileStemForLabel(label)});
    } else {
        jobs.append({parser.isSet(textOpt) ? parser.value(textOpt) : QString(), pos[1]});
    }

    if (!QDir().mkpath(dir)) {
        std::fprintf(stderr, "Cannot create folder %s\n", qPrintable(dir));
        return 1;
    }

    for (const auto& [label, stem] : jobs) {
        if (parser.isSet(svgOpt)) {
            QString error;
            if (!bd::writeSvgSheet(bd::buildFrames(design, label.isNull() ? nullptr : &label), o, stem + ".svg", &error)) {
                std::fprintf(stderr, "%s\n", qPrintable(error));
                return 1;
            }
            std::printf("%s.svg\n", qPrintable(stem));
            continue;
        }
        for (int k : scales) {
            o.scale = k;
            const QString out = stem + (k > 1 ? QStringLiteral("@%1x").arg(k) : QString());
            const bd::SpriteSheet sheet = bd::renderSheet(design, o, label.isNull() ? nullptr : &label);
            if (!write(sheet, out))
                return 1;
        }
    }
    return 0;
}

#pragma once

#include "core/Design.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

namespace bd {

// skin.json: one manifest for every sprite sheet exported into a folder, so plug-in,
// web and game code can find each control's frames without measuring images.

struct SkinImage {
    int scale = 1;
    QString file;          // relative to skin.json
    QJsonObject sheetMeta; // SpriteSheet::meta for this image
};

struct SkinControl {
    QString id;            // unique in the skin, e.g. "play" or "gain-knob"
    QString label;
    Design design;
    QVector<SkinImage> images; // one per exported scale
};

QJsonObject skinControlJson(const SkinControl& c);

// Adds or replaces controls (by id) in an existing skin object (which may be empty).
QJsonObject mergeSkin(const QJsonObject& existing, const QVector<SkinControl>& controls);

enum class LoaderKind { Juce, Css, IPlug2, Hise, React };

struct LoaderFile {
    QString name;          // relative path, e.g. "loaders/juce/ButtonDesignerSkin.h"
    QString content;
};

QString loaderName(LoaderKind k);

// Merges the controls into <dir>/skin.json and writes the chosen loader code under <dir>/loaders.
// Returns the files written; failures are appended to *errors.
QStringList writeSkinFiles(const QString& dir, const QVector<SkinControl>& controls,
                           const QList<LoaderKind>& loaders, QStringList* errors);
QVector<LoaderFile> loaderFiles(LoaderKind k, const QJsonObject& skin);

// A C/JS identifier from a control id, e.g. "gain-knob" -> "gainKnob".
QString identifierFor(const QString& id, bool upperFirst = false);

} // namespace bd

#pragma once

// The voices of Generate Voice, Narration Studio and Generate Dialogue, listed the same way in each: a voice's name,
// its accent and whether it's downloaded. Without a choice of its own, a list starts on the voice last used in
// Generate Voice.

#include "core/Voice.h"

#include <QComboBox>
#include <QObject>
#include <QSettings>
#include <algorithm>

inline QString lastVoiceId() { return QSettings().value(QStringLiteral("voice/id"), QStringLiteral("af_heart")).toString(); }

inline void fillVoicePicker(QComboBox* box, QString current = {})
{
    if (current.isEmpty())
        current = box->count() ? box->currentData().toString() : lastVoiceId();
    box->clear();
    for (const auto& v : localVoiceCatalog()) {
        const QString accent = v.language == QLatin1String("en-gb") ? QObject::tr("UK") : QObject::tr("US");
        const QString gender = v.id.size() > 1 && v.id.at(1) == QLatin1Char('f') ? QObject::tr("female") : QObject::tr("male");
        box->addItem(QObject::tr("%1 · %2, %3 · %4").arg(v.name, accent, gender,
                                                         voiceAssetInstalled(v.asset) ? QObject::tr("Installed") : QObject::tr("Download")),
                     v.id);
    }
    box->setCurrentIndex(std::max(0, box->findData(current)));
}

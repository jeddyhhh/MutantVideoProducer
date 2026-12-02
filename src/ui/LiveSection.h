#pragma once

#include "ui/Theme.h"

#include <QLayout>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

// A section of the Live tab: a title that folds its settings away (remembered).
class LiveSection : public QWidget {
public:
    LiveSection(const QString& title, const QString& key, QLayout* body)
    {
        setObjectName(QStringLiteral("liveSection_") + key);
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto* header = new QToolButton;
        header->setText(title);
        header->setCheckable(true);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setAutoRaise(true);
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        theme::style(header, QStringLiteral("QToolButton { font-weight: bold; text-align: left; padding: 3px; border-bottom: 1px solid @line; }"));
        auto* content = new QWidget;
        content->setLayout(body);
        v->addWidget(header);
        v->addWidget(content);
        const QString setting = QStringLiteral("live/section/") + key;
        auto apply = [header, content](bool open) {
            header->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            content->setVisible(open);
        };
        const bool open = QSettings().value(setting, true).toBool();
        header->setChecked(open);
        apply(open);
        connect(header, &QToolButton::toggled, this, [apply, setting](bool on) {
            apply(on);
            QSettings().setValue(setting, on);
        });
    }
};

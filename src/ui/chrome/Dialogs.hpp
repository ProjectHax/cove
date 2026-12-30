#pragma once

#include <QString>

class QWidget;

namespace cove::Dialogs {

bool question(QWidget* parent, const QString& title, const QString& text,
              const QString& yesText = {}, const QString& noText = {});

void warning(QWidget* parent, const QString& title, const QString& text);

void critical(QWidget* parent, const QString& title, const QString& text);

QString getText(QWidget* parent, const QString& title, const QString& label,
                const QString& initial = {}, bool* ok = nullptr);

QString getPassword(QWidget* parent, const QString& title, const QString& label,
                    bool* ok = nullptr, const QString& okText = {});

} // namespace cove::Dialogs

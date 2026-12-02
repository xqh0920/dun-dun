#pragma once

#include <QDialog>

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);

private slots:
    void accept() override;
    void openCacheDirectory();

private:
    QComboBox *m_theme = nullptr;
    QComboBox *m_hotkey = nullptr;
    QSpinBox *m_reminderGB = nullptr;
    QSpinBox *m_retention = nullptr;
    QSpinBox *m_indexStaleDays = nullptr;
    QCheckBox *m_autostart = nullptr;
    QLineEdit *m_cache = nullptr;
};

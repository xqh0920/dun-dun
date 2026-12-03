#pragma once

#include <QDialog>

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QVBoxLayout;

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
    QCheckBox *m_aiEnabled = nullptr;
    QComboBox *m_aiProvider = nullptr;
    QLineEdit *m_aiKey = nullptr;
    QLabel *m_aiKeyStatus = nullptr;
    QCheckBox *m_visionEnabled = nullptr;
    QLineEdit *m_visionEndpoint = nullptr;
    QLineEdit *m_visionModel = nullptr;
    bool m_aiToggling = false;
    bool m_aiKeyClear = false;
};

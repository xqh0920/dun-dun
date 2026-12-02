#pragma once

#include <QDialog>
#include <QStringList>
#include <QVector>

class QListWidget;
class QTableWidget;
class QLabel;
class QPushButton;
class QSpinBox;

class QuarantineDialog : public QDialog
{
    Q_OBJECT

public:
    explicit QuarantineDialog(QWidget *parent = nullptr);
    ~QuarantineDialog() override;

private slots:
    void refreshBatches();
    void loadCurrentBatch();
    void restoreSelected();
    void deleteSelected();
    void restoreAll();
    void deleteAll();
    void openFolder();
    void cleanupExpired();

private:
    QString baseDir() const;
    QString selectedBatchDir() const;
    QVector<int> selectedRows() const;
    bool confirmRestore(const QVector<int> &rows);
    bool restoreRows(const QVector<int> &rows);
    bool deleteRows(const QVector<int> &rows);
    bool readManifest(const QString &batchDir, QVector<QStringList> &rows);
    bool writeManifest(const QString &batchDir, const QVector<QStringList> &rows);
    bool moveFile(const QString &src, const QString &dst, QString &error);
    void updateStatus();

    QListWidget *m_batches = nullptr;
    QTableWidget *m_entries = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_batchInfo = nullptr;
    QLabel *m_capacity = nullptr;
    QSpinBox *m_retention = nullptr;
    QPushButton *m_restore = nullptr;
    QPushButton *m_delete = nullptr;
    QVector<QStringList> m_rows;
    QVector<int> m_batchRows; // file row -> manifest index
    QString m_loadedBatch;
};

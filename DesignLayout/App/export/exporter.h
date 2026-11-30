#ifndef EXPORTER_H
#define EXPORTER_H

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVector>

// Writes the dashboard's export files. QML reaches it as `exporter`
// (context property set in main.cpp).
//
// Per-card PNG export (driven by ExportButton.qml):
//   exporter.beginCardExport(n)
//   card.grabToImage(r => exporter.addCardImage(i, card.title, r.image), size2x)
//   ... once all n are in:
//   exporter.finishCardExport(folderUrl, graphController.fileName)
// The files go into a new folder DataScope_<dataset>_<yyyyMMdd-HHmm>/ as
// 01_<card title>.png, 02_..., in dashboard order.
//
// Results come back through exportFinished(path) / exportFailed(message).
// No UI here, so everything is unit-tested in tests/tst_exporter.cpp.
class Exporter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit Exporter(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString lastError() const { return m_lastError; }

    // ---- File naming (static so tests can pin the time) ----

    // Makes text safe as a file or folder name on Mac, Windows and Linux:
    // illegal characters and spaces become '_', at most 60 characters.
    // An empty result becomes `fallback`.
    static QString sanitize(const QString &text, const QString &fallback = QStringLiteral("dataset"));

    // "DataScope_<dataset>_<yyyyMMdd-HHmm>". The dataset's extension is dropped
    // ("sales 2024.csv" -> "DataScope_sales_2024_20261123-1630").
    static QString fileStem(const QString &datasetName, const QDateTime &when);

    // A path from a QML FileDialog/FolderDialog (file:// URL) or a plain path.
    static QString localPath(const QVariant &urlOrPath);

    Q_INVOKABLE QString suggestedName(const QString &datasetName, const QString &extension) const;
    Q_INVOKABLE QUrl defaultFolder() const;

    // ---- Per-card PNG export ----
    Q_INVOKABLE void beginCardExport(int expectedCards);
    // `image` is ItemGrabResult.image from QML. A null image is recorded as
    // a failed card (its slot is skipped, the rest still export).
    Q_INVOKABLE void addCardImage(int index, const QString &title, const QVariant &image);
    Q_INVOKABLE int receivedCards() const { return m_received; }
    // Writes the folder inside `parentFolder`. Returns its path ("" on failure).
    Q_INVOKABLE QString finishCardExport(const QVariant &parentFolder, const QString &datasetName);

    // For the QML side to report problems it found itself (e.g. no charts shown).
    Q_INVOKABLE void reportError(const QString &message);

    // The time used for names; tests set it so the names are predictable.
    void setClock(const QDateTime &fixed) { m_fixedClock = fixed; }

signals:
    void busyChanged();
    void lastErrorChanged();
    void exportFinished(const QString &path);
    void exportFailed(const QString &message);

private:
    struct Card {
        QString title;
        QImage image;
        bool received = false;
    };

    QDateTime now() const;
    void setBusy(bool busy);
    void fail(const QString &message);
    void succeed(const QString &path);
    // Writes the received cards as PNGs into a new folder in `parentDir`.
    QString writeCardFolder(const QString &parentDir, const QString &datasetName, QString *error) const;

    QVector<Card> m_cards;
    int m_received = 0;
    bool m_busy = false;
    QString m_lastError;
    QDateTime m_fixedClock;
};

#endif // EXPORTER_H

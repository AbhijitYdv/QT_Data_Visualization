#ifndef EXPORTER_H
#define EXPORTER_H

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

class QAbstractItemModel;

// Writes the dashboard's export files. QML reaches it as `exporter`
// (context property set in main.cpp).
//
// Per-card PNG zip export (driven by ExportButton.qml):
//   exporter.beginCardExport(n)
//   card.grabToImage(r => exporter.addCardImage(i, card.title, r.image), size2x)
//   ... once all n are in:
//   exporter.finishCardExport(zipFileUrl)
// Writes one zip holding a folder named after the zip file
// (DataScope_<dataset>_<yyyyMMdd-HHmm>/) with 01_<card title>.png,
// 02_..., in dashboard order.
//
// PDF export uses the same card calls, plus an optional summary-tiles image:
//   exporter.beginCardExport(n); ...addCardImage(...)...
//   exporter.finishPdfExport(pdfFileUrl, graphController.tableModel,
//       { dataset, filter, rows, xColumn, yColumn })
// Page 1: header (dataset, rows, filter, date, columns), summary tiles for the
// Y column (rows, min, max, average, median - drawn as text), up to 4 charts.
// More charts continue 4 to a page (any number of charts). Each chart gets a
// caption: its title in bold and the `caption` passed with it (its settings).
// Then: five-number summary of each number column of the rows shown
// (ID columns such as "id" or 1, 2, 3 ... are left out and listed).
// With info "includeTable": true, then the data table (rows shown, in order;
// first 2,000 rows and 14 columns).
//
// Results come back through exportFinished(path) / exportFailed(message).
// No UI here, so everything is unit-tested in tests/tst_exporter.cpp.
class Exporter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    // True while QML is grabbing charts: PluginView passes it to each chart
    // view as `exporting`, so the views hide their controls (sliders, pickers).
    Q_PROPERTY(bool capturing READ capturing WRITE setCapturing NOTIFY capturingChanged)

public:
    explicit Exporter(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString lastError() const { return m_lastError; }
    bool capturing() const { return m_capturing; }
    void setCapturing(bool capturing);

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
    // `caption` is printed under the chart in PDFs (e.g. "X: date · Y: price").
    Q_INVOKABLE void addCardImage(int index, const QString &title, const QVariant &image,
                                  const QString &caption = QString());
    // A chart left out on purpose (e.g. the map without coordinates): no
    // image and no "could not be captured" warning.
    Q_INVOKABLE void skipCard(int index);
    Q_INVOKABLE int receivedCards() const { return m_received; }
    // Writes the zip (".zip" is added if missing). Returns its path ("" on failure).
    Q_INVOKABLE QString finishCardExport(const QVariant &zipFile);

    // ---- PDF export ----
    Q_INVOKABLE void setSummaryImage(const QVariant &image);
    // `model` is the filtered table model; `info` has "dataset", "filter"
    // (e.g. "Region = West", empty for none), "rows" and optionally
    // "includeTable" (adds the data table pages). ".pdf" is added if
    // missing. Returns the PDF's path ("" on failure).
    Q_INVOKABLE QString finishPdfExport(const QVariant &pdfFile, QObject *model,
                                        const QVariantMap &info);

    // Charts per PDF page (2 x 2).
    static constexpr int kChartsPerPage = 4;
    // Data table (info "includeTable": true): at most this many rows / columns.
    static constexpr int kMaxTableRows = 2000;
    static constexpr int kMaxTableColumns = 14;

    // Numbers in PDFs: thousands separators, up to 4 decimals, no trailing
    // zeros ("1,550,000", "-74.906"), scientific notation for very large or
    // very small values, "–" for none.
    static QString formatNumber(double value, int maxDecimals = 4);
    // "Dec 1, 2026, 10:59 AM"
    static QString formatDate(const QDateTime &when);

    // For the QML side to report problems it found itself (e.g. no charts shown).
    Q_INVOKABLE void reportError(const QString &message);

    // The time used for names; tests set it so the names are predictable.
    void setClock(const QDateTime &fixed) { m_fixedClock = fixed; }

signals:
    void busyChanged();
    void lastErrorChanged();
    void capturingChanged();
    void exportFinished(const QString &path);
    void exportFailed(const QString &message);

private:
    struct Card {
        QString title;
        QString caption;
        QImage image;
        bool received = false;
        bool leftOut = false; // skipped on purpose, not a failure
    };

    QDateTime now() const;
    void setBusy(bool busy);
    void fail(const QString &message);
    void succeed(const QString &path);
    // Writes the received cards as PNGs into a zip at `zipPath`.
    bool writeCardZip(const QString &zipPath, QString *error) const;

    bool writePdf(const QString &pdfPath, const QAbstractItemModel *model,
                  const QVariantMap &info, QString *error) const;
    // Adds ".<extension>" unless the path already ends with it.
    static QString withExtension(const QString &path, const QString &extension);

    QVector<Card> m_cards;
    QImage m_summaryImage;
    int m_received = 0;
    bool m_busy = false;
    bool m_capturing = false;
    QString m_lastError;
    QDateTime m_fixedClock;
};

#endif // EXPORTER_H

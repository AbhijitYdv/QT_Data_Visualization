#include "exporter.h"

#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
constexpr int kMaxNameLength = 60;

bool isWindowsReservedName(const QString &name)
{
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"),
        QRegularExpression::CaseInsensitiveOption);
    return reserved.match(name).hasMatch();
}
} // namespace

Exporter::Exporter(QObject *parent)
    : QObject(parent)
{
}

// ---------------- File naming ----------------

QString Exporter::sanitize(const QString &text, const QString &fallback)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        const bool illegal = c.unicode() < 0x20
                             || QStringLiteral("\\/:*?\"<>|").contains(c)
                             || c.isSpace();
        out += illegal ? QLatin1Char('_') : c;
    }

    // "a__b" -> "a_b"; no '_' or '.' at either end (Windows drops trailing dots).
    static const QRegularExpression repeats(QStringLiteral("_{2,}"));
    out.replace(repeats, QStringLiteral("_"));
    while (!out.isEmpty() && (out.front() == QLatin1Char('_') || out.front() == QLatin1Char('.')))
        out.remove(0, 1);
    while (!out.isEmpty() && (out.back() == QLatin1Char('_') || out.back() == QLatin1Char('.')))
        out.chop(1);

    if (out.size() > kMaxNameLength) {
        out.truncate(kMaxNameLength);
        while (!out.isEmpty() && (out.back() == QLatin1Char('_') || out.back() == QLatin1Char('.')))
            out.chop(1);
    }

    if (out.isEmpty())
        return fallback;
    if (isWindowsReservedName(out))
        out.prepend(QLatin1Char('_'));
    return out;
}

QString Exporter::fileStem(const QString &datasetName, const QDateTime &when)
{
    const QString base = QFileInfo(datasetName).completeBaseName();
    return QStringLiteral("DataScope_%1_%2")
        .arg(sanitize(base), when.toString(QStringLiteral("yyyyMMdd-HHmm")));
}

QString Exporter::localPath(const QVariant &urlOrPath)
{
    if (urlOrPath.metaType().id() == QMetaType::QUrl) {
        const QUrl url = urlOrPath.toUrl();
        return url.isLocalFile() ? url.toLocalFile() : url.toString();
    }
    const QString text = urlOrPath.toString();
    if (text.startsWith(QLatin1String("file:")))
        return QUrl(text).toLocalFile();
    return text;
}

QString Exporter::suggestedName(const QString &datasetName, const QString &extension) const
{
    QString ext = extension;
    if (ext.startsWith(QLatin1Char('.')))
        ext.remove(0, 1);
    const QString stem = fileStem(datasetName, now());
    return ext.isEmpty() ? stem : stem + QLatin1Char('.') + ext;
}

QUrl Exporter::defaultFolder() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    return QUrl::fromLocalFile(dir);
}

// ---------------- Per-card PNG export ----------------

void Exporter::beginCardExport(int expectedCards)
{
    m_cards.clear();
    m_received = 0;
    if (m_busy) {
        // A previous export never finished (e.g. a grab callback never came back).
        setBusy(false);
    }
    if (expectedCards <= 0) {
        fail(tr("No charts are shown, so there is nothing to export."));
        return;
    }
    m_cards.resize(expectedCards);
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        emit lastErrorChanged();
    }
    setBusy(true);
}

void Exporter::addCardImage(int index, const QString &title, const QVariant &image)
{
    if (index < 0 || index >= m_cards.size()) {
        qWarning() << "Exporter: card index" << index << "out of range" << m_cards.size();
        return;
    }
    Card &card = m_cards[index];
    if (card.received)
        return; // a callback fired twice; keep the first
    card.title = title;
    if (image.canConvert<QImage>())
        card.image = qvariant_cast<QImage>(image);
    card.received = true;
    ++m_received;
}

QString Exporter::finishCardExport(const QVariant &parentFolder, const QString &datasetName)
{
    QString error;
    const QString path = writeCardFolder(localPath(parentFolder), datasetName, &error);
    m_cards.clear();
    m_received = 0;

    if (path.isEmpty()) {
        fail(error);
        return QString();
    }
    if (!error.isEmpty()) {
        // Some cards were skipped: still a success, but say so.
        m_lastError = error;
        emit lastErrorChanged();
    }
    succeed(path);
    return path;
}

QString Exporter::writeCardFolder(const QString &parentDir, const QString &datasetName,
                                  QString *error) const
{
    const QFileInfo parentInfo(parentDir);
    if (parentDir.isEmpty() || !parentInfo.isDir()) {
        *error = tr("The folder \"%1\" doesn't exist.").arg(parentDir);
        return QString();
    }
    if (!parentInfo.isWritable()) {
        *error = tr("Can't write to \"%1\".").arg(parentDir);
        return QString();
    }

    // DataScope_<dataset>_<time>, or ..._2, _3 if that folder is already there.
    QDir parent(parentDir);
    const QString stem = fileStem(datasetName, now());
    QString folderName = stem;
    for (int n = 2; parent.exists(folderName); ++n)
        folderName = QStringLiteral("%1_%2").arg(stem).arg(n);
    if (!parent.mkdir(folderName)) {
        *error = tr("Couldn't create the folder \"%1\" in \"%2\".").arg(folderName, parentDir);
        return QString();
    }
    QDir folder(parent.filePath(folderName));

    int written = 0;
    int skipped = 0;
    for (const Card &card : m_cards) {
        if (!card.received || card.image.isNull()) {
            ++skipped;
            continue;
        }
        const QString name = QStringLiteral("%1_%2.png")
                                 .arg(written + 1, 2, 10, QLatin1Char('0'))
                                 .arg(sanitize(card.title, QStringLiteral("chart")));
        QImageWriter writer(folder.filePath(name), "png");
        if (!writer.write(card.image)) {
            *error = tr("Couldn't save \"%1\": %2").arg(name, writer.errorString());
            folder.removeRecursively();
            return QString();
        }
        ++written;
    }

    if (written == 0) {
        *error = tr("None of the charts could be captured.");
        folder.removeRecursively();
        return QString();
    }
    if (skipped > 0)
        *error = tr("%n chart(s) could not be captured and were left out.", nullptr, skipped);
    return folder.absolutePath();
}

// ---------------- Status ----------------

void Exporter::reportError(const QString &message)
{
    fail(message);
}

QDateTime Exporter::now() const
{
    return m_fixedClock.isValid() ? m_fixedClock : QDateTime::currentDateTime();
}

void Exporter::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Exporter::fail(const QString &message)
{
    m_cards.clear();
    m_received = 0;
    m_lastError = message;
    emit lastErrorChanged();
    setBusy(false);
    emit exportFailed(message);
}

void Exporter::succeed(const QString &path)
{
    setBusy(false);
    emit exportFinished(path);
}

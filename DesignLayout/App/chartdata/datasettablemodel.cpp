#include "datasettablemodel.h"

#include <QRegularExpression>
#include "parserutils.h"

#include <algorithm>
#include <cmath>

DatasetTableModel::DatasetTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void DatasetTableModel::setSource(const GraphTable &table, const QVector<int> &rows)
{
    beginResetModel();
    const bool sameColumns = table.headers == m_table.headers;
    m_table = table;
    m_rows = rows;
    if (!sameColumns) { // a different dataset: back to file order
        m_sortColumn = -1;
        m_ascending = true;
    }
    applySort();
    endResetModel();
    emit countChanged();
    if (!sameColumns)
        emit sortChanged();
}

void DatasetTableModel::clear()
{
    setSource(GraphTable(), {});
}

void DatasetTableModel::sortByColumn(int column)
{
    if (column < 0 || column >= m_table.headers.size())
        return;
    if (column == m_sortColumn)
        m_ascending = !m_ascending;
    else {
        m_sortColumn = column;
        m_ascending = true;
    }
    beginResetModel();
    applySort();
    endResetModel();
    emit sortChanged();
}

// Numbers and dates sort by value, text alphabetically (ignoring case).
// Cells that are empty or don't parse always go last, in either direction.
void DatasetTableModel::applySort()
{
    m_order = m_rows;
    if (m_sortColumn < 0)
        return;

    const int col = m_sortColumn;
    const int type = m_table.types.value(col);
    const bool asc = m_ascending;

    if (type == static_cast<int>(CellType::Text)) {
        std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) {
            const QString &x = m_table.rows.at(a).at(col);
            const QString &y = m_table.rows.at(b).at(col);
            if (x.isEmpty() != y.isEmpty())
                return y.isEmpty();
            const int c = x.compare(y, Qt::CaseInsensitive);
            return asc ? c < 0 : c > 0;
        });
        return;
    }

    // Parse each cell once, not once per comparison.
    const bool isDate = type == static_cast<int>(CellType::Date);
    QVector<double> key(m_table.rows.size(), NAN); // indexed by row number
    for (int r : std::as_const(m_order)) {
        double v = NAN;
        const QString &cell = m_table.rows.at(r).at(col);
        if (isDate ? !Parsers::parseDate(cell, &v) : !Parsers::parseNumber(cell, &v))
            v = NAN;
        key[r] = v;
    }
    std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) {
        const double x = key.at(a), y = key.at(b);
        if (std::isnan(x) != std::isnan(y))
            return std::isnan(y);
        return asc ? x < y : x > y;
    });
}

bool DatasetTableModel::isNumericColumn(int column) const
{
    return column >= 0 && column < m_table.types.size()
           && m_table.types.at(column) != static_cast<int>(CellType::Text);
}

int DatasetTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_order.size());
}

int DatasetTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_table.headers.size());
}

// "8804000" -> "8,804,000", "-1234.50" -> "-1,234.50": thousands separators,
// the cell's own decimals kept. Anything else (1e6, "$12", text) as it is.
QString DatasetTableModel::formatNumberCell(const QString &cell)
{
    static const QRegularExpression plain(QStringLiteral("^\\s*([-+]?)(\\d+)(\\.\\d+)?\\s*$"));
    const QRegularExpressionMatch m = plain.match(cell);
    if (!m.hasMatch() || m.captured(2).size() < 4)
        return cell;
    QString digits = m.captured(2);
    for (int i = int(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(i, QLatin1Char(','));
    return (m.captured(1) == QLatin1String("-") ? QStringLiteral("-") : QString()) + digits
           + m.captured(3);
}

QVariant DatasetTableModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    switch (role) {
    case Qt::DisplayRole:
        return m_table.rows.at(m_order.at(index.row())).at(index.column());
    case NumericRole:
        return isNumericColumn(index.column());
    case ValueRole: {
        const int type = m_table.types.value(index.column());
        if (type == static_cast<int>(CellType::Text))
            return {};
        const QString &cell = m_table.rows.at(m_order.at(index.row())).at(index.column());
        double v = 0.0;
        const bool ok = type == static_cast<int>(CellType::Date) ? Parsers::parseDate(cell, &v)
                                                                 : Parsers::parseNumber(cell, &v);
        if (!ok || !std::isfinite(v))
            return {};
        return v;
    }
    case SourceRowRole:
        return m_order.at(index.row());
    case FormattedRole: {
        const QString &cell = m_table.rows.at(m_order.at(index.row())).at(index.column());
        if (m_table.types.value(index.column()) != static_cast<int>(CellType::Number))
            return cell;
        return formatNumberCell(cell);
    }
    default:
        return {};
    }
}

QVariant DatasetTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role == ColumnTypeRole && orientation == Qt::Horizontal)
        return section >= 0 && section < m_table.types.size() ? QVariant(m_table.types.at(section))
                                                                : QVariant();
    if (role != Qt::DisplayRole)
        return {};
    if (orientation == Qt::Horizontal)
        return m_table.headers.value(section);
    return section + 1;
}

QHash<int, QByteArray> DatasetTableModel::roleNames() const
{
    QHash<int, QByteArray> names = QAbstractTableModel::roleNames();
    names.insert(NumericRole, "numeric");
    names.insert(ValueRole, "value");
    names.insert(SourceRowRole, "sourceRow");
    names.insert(ColumnTypeRole, "columnType");
    names.insert(FormattedRole, "formatted");
    return names;
}

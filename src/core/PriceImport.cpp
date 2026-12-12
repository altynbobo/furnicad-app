#include "core/PriceImport.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QXmlStreamReader>
#include <algorithm>
#include <cstring>

namespace fc {

// ================= deflate (по мотивам puff.c Марка Адлера) =================

namespace {

struct Huffman {
    short count[16];
    short symbol[320];
};

class Inflater {
public:
    Inflater(const QByteArray& in) : m_in(reinterpret_cast<const unsigned char*>(in.constData())), m_len(in.size()) {}

    bool run()
    {
        int last;
        do {
            last = bits(1);
            const int type = bits(2);
            if (m_err) return false;
            bool ok;
            if (type == 0) ok = stored();
            else if (type == 1) ok = fixedBlock();
            else if (type == 2) ok = dynamicBlock();
            else return false;
            if (!ok || m_err) return false;
        } while (!last);
        return true;
    }

    QByteArray out;

private:
    int bits(int need)
    {
        long val = m_bitbuf;
        while (m_bitcnt < need) {
            if (m_pos >= m_len) { m_err = true; return 0; }
            val |= long(m_in[m_pos++]) << m_bitcnt;
            m_bitcnt += 8;
        }
        m_bitbuf = int(val >> need);
        m_bitcnt -= need;
        return int(val & ((1L << need) - 1));
    }

    bool stored()
    {
        m_bitbuf = 0;
        m_bitcnt = 0;
        if (m_pos + 4 > m_len) return false;
        const unsigned len = m_in[m_pos] | (m_in[m_pos + 1] << 8);
        const unsigned nlen = m_in[m_pos + 2] | (m_in[m_pos + 3] << 8);
        m_pos += 4;
        if (len != (~nlen & 0xffff) || m_pos + len > m_len) return false;
        out.append(reinterpret_cast<const char*>(m_in + m_pos), int(len));
        m_pos += len;
        return true;
    }

    int decode(const Huffman& h)
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= bits(1);
            if (m_err) return -1;
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }

    static int construct(Huffman& h, const short* length, int n)
    {
        std::memset(h.count, 0, sizeof(h.count));
        for (int s = 0; s < n; ++s) h.count[length[s]]++;
        if (h.count[0] == n) return 0;
        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left <<= 1;
            left -= h.count[len];
            if (left < 0) return left;
        }
        short offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = short(offs[len] + h.count[len]);
        for (int s = 0; s < n; ++s)
            if (length[s] != 0) h.symbol[offs[length[s]]++] = short(s);
        return left;
    }

    bool codes(const Huffman& lencode, const Huffman& distcode)
    {
        static const short lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                       3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const short dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
                                        6145, 8193, 12289, 16385, 24577};
        static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                       6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int symbol = decode(lencode);
            if (symbol < 0) return false;
            if (symbol < 256) {
                out.append(char(symbol));
            } else if (symbol == 256) {
                return true;
            } else {
                symbol -= 257;
                if (symbol >= 29) return false;
                const int len = lbase[symbol] + bits(lext[symbol]);
                const int ds = decode(distcode);
                if (ds < 0 || ds >= 30) return false;
                const int dist = dbase[ds] + bits(dext[ds]);
                if (m_err || dist > out.size()) return false;
                const int from = out.size() - dist;
                for (int i = 0; i < len; ++i) out.append(out.at(from + i));
            }
        }
    }

    bool fixedBlock()
    {
        static Huffman lencode, distcode;
        static bool built = false;
        if (!built) {
            short lengths[288];
            int s = 0;
            for (; s < 144; ++s) lengths[s] = 8;
            for (; s < 256; ++s) lengths[s] = 9;
            for (; s < 280; ++s) lengths[s] = 7;
            for (; s < 288; ++s) lengths[s] = 8;
            construct(lencode, lengths, 288);
            for (s = 0; s < 30; ++s) lengths[s] = 5;
            construct(distcode, lengths, 30);
            built = true;
        }
        return codes(lencode, distcode);
    }

    bool dynamicBlock()
    {
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        short lengths[320];
        const int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
        if (m_err || nlen > 286 || ndist > 30) return false;
        int index;
        for (index = 0; index < ncode; ++index) lengths[order[index]] = short(bits(3));
        for (; index < 19; ++index) lengths[order[index]] = 0;
        Huffman lencode, distcode;
        if (construct(lencode, lengths, 19) != 0) return false;
        index = 0;
        while (index < nlen + ndist) {
            int symbol = decode(lencode);
            if (symbol < 0) return false;
            if (symbol < 16) {
                lengths[index++] = short(symbol);
            } else {
                int len = 0;
                if (symbol == 16) {
                    if (index == 0) return false;
                    len = lengths[index - 1];
                    symbol = 3 + bits(2);
                } else if (symbol == 17) {
                    symbol = 3 + bits(3);
                } else {
                    symbol = 11 + bits(7);
                }
                if (index + symbol > nlen + ndist) return false;
                while (symbol--) lengths[index++] = short(len);
            }
        }
        if (lengths[256] == 0) return false;
        int err = construct(lencode, lengths, nlen);
        if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1)) return false;
        err = construct(distcode, lengths + nlen, ndist);
        if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1)) return false;
        return codes(lencode, distcode);
    }

    const unsigned char* m_in;
    qsizetype m_len;
    qsizetype m_pos = 0;
    int m_bitbuf = 0;
    int m_bitcnt = 0;
    bool m_err = false;
};

quint32 le32(const char* p)
{
    quint32 v;
    std::memcpy(&v, p, 4);
    return v;
}
quint16 le16(const char* p)
{
    quint16 v;
    std::memcpy(&v, p, 2);
    return v;
}

// Прочитать все файлы zip-архива: имя → содержимое
QHash<QString, QByteArray> readZip(const QByteArray& z, QString* error)
{
    QHash<QString, QByteArray> files;
    // Конец центрального каталога
    qsizetype eocd = -1;
    for (qsizetype i = z.size() - 22; i >= 0 && i >= z.size() - 22 - 65535; --i)
        if (le32(z.constData() + i) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) {
        if (error) *error = "это не xlsx (zip) файл";
        return files;
    }
    const int entries = le16(z.constData() + eocd + 10);
    qsizetype cd = le32(z.constData() + eocd + 16);
    for (int e = 0; e < entries; ++e) {
        if (cd + 46 > z.size() || le32(z.constData() + cd) != 0x02014b50) break;
        const char* h = z.constData() + cd;
        const int method = le16(h + 10);
        const quint32 csize = le32(h + 20);
        const int nlen = le16(h + 28), xlen = le16(h + 30), clen = le16(h + 32);
        const quint32 lho = le32(h + 42);
        const QString name = QString::fromUtf8(h + 46, nlen);
        cd += 46 + nlen + xlen + clen;
        if (qsizetype(lho) + 30 > z.size()) continue;
        const char* lh = z.constData() + lho;
        if (le32(lh) != 0x04034b50) continue;
        const qsizetype data = lho + 30 + le16(lh + 26) + le16(lh + 28);
        if (data + qsizetype(csize) > z.size()) continue;
        const QByteArray raw = z.mid(data, csize);
        if (method == 0) files.insert(name, raw);
        else if (method == 8) {
            bool ok = false;
            const QByteArray d = inflateRaw(raw, &ok);
            if (ok) files.insert(name, d);
        }
    }
    return files;
}

int columnIndex(const QString& ref)
{
    int c = 0;
    for (const QChar ch : ref) {
        if (!ch.isLetter()) break;
        c = c * 26 + (ch.toUpper().unicode() - 'A' + 1);
    }
    return c - 1;
}

} // namespace

QByteArray inflateRaw(const QByteArray& data, bool* ok)
{
    Inflater inf(data);
    const bool r = inf.run();
    if (ok) *ok = r;
    return r ? inf.out : QByteArray();
}

Table readXlsx(const QString& path, QString* error)
{
    Table t;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return t;
    }
    const auto files = readZip(f.readAll(), error);
    if (files.isEmpty()) return t;

    // Общие строки
    QStringList shared;
    if (files.contains("xl/sharedStrings.xml")) {
        QXmlStreamReader x(files["xl/sharedStrings.xml"]);
        QString cur;
        bool inSi = false;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isStartElement() && x.name() == QLatin1String("si")) { inSi = true; cur.clear(); }
            else if (x.isEndElement() && x.name() == QLatin1String("si")) { inSi = false; shared << cur; }
            else if (inSi && x.isStartElement() && x.name() == QLatin1String("t")) cur += x.readElementText();
        }
    }

    // Первый лист
    QStringList sheets;
    for (auto it = files.begin(); it != files.end(); ++it)
        if (it.key().startsWith("xl/worksheets/sheet") && it.key().endsWith(".xml")) sheets << it.key();
    std::sort(sheets.begin(), sheets.end(), [](const QString& a, const QString& b) {
        return QString(a).remove(QRegularExpression("\\D")).toInt() < QString(b).remove(QRegularExpression("\\D")).toInt();
    });
    if (sheets.isEmpty()) {
        if (error) *error = "в книге нет листов";
        return t;
    }
    QXmlStreamReader x(files[sheets.first()]);
    QStringList row;
    int rowIndex = -1;
    QString cellRef, cellType, value;
    bool inCell = false;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            if (x.name() == QLatin1String("row")) {
                const int r = x.attributes().value("r").toInt() - 1;
                while (t.size() < r) t.append(QStringList()); // пропущенные пустые строки
                row.clear();
                rowIndex = r;
            } else if (x.name() == QLatin1String("c")) {
                inCell = true;
                cellRef = x.attributes().value("r").toString();
                cellType = x.attributes().value("t").toString();
                value.clear();
            } else if (inCell && (x.name() == QLatin1String("v") || x.name() == QLatin1String("t"))) {
                value += x.readElementText();
            }
        } else if (x.isEndElement()) {
            if (x.name() == QLatin1String("c")) {
                inCell = false;
                QString v = value;
                if (cellType == "s") v = shared.value(value.toInt());
                const int col = cellRef.isEmpty() ? row.size() : columnIndex(cellRef);
                while (row.size() < col) row << QString();
                if (col >= 0) {
                    if (row.size() == col) row << v;
                    else row[col] = v;
                }
            } else if (x.name() == QLatin1String("row")) {
                if (rowIndex >= 0 && rowIndex == t.size()) t.append(row);
                else t.append(row);
            }
        }
    }
    if (x.hasError() && error) *error = "ошибка XML листа: " + x.errorString();
    return t;
}

static QString decodeCp1251(const QByteArray& b)
{
    // Верхняя половина Windows-1251
    static const char16_t hi[128] = {
        0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
        0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0020, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
        0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
        0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457};
    QString s;
    s.reserve(b.size());
    for (const char c : b) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x80) s += QChar(u);
        else if (u < 0xC0) s += QChar(hi[u - 0x80]);
        else s += QChar(char16_t(0x0410 + (u - 0xC0))); // А..я подряд
    }
    return s;
}

Table readCsv(const QString& path, QString* error)
{
    Table t;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return t;
    }
    QByteArray raw = f.readAll();
    if (raw.startsWith("\xEF\xBB\xBF")) raw = raw.mid(3);
    auto dec = QStringDecoder(QStringDecoder::Utf8);
    QString text = dec(raw);
    if (dec.hasError()) text = decodeCp1251(raw);

    // Разделитель: самый частый из ; , \t в первых строках (вне кавычек)
    const QString sample = text.left(4000);
    int cnt[3] = {0, 0, 0};
    bool q = false;
    for (const QChar c : sample) {
        if (c == '"') q = !q;
        else if (!q) {
            if (c == ';') ++cnt[0];
            else if (c == ',') ++cnt[1];
            else if (c == '\t') ++cnt[2];
        }
    }
    QChar sep = ';';
    if (cnt[2] > cnt[0] && cnt[2] > cnt[1]) sep = '\t';
    else if (cnt[1] > cnt[0]) sep = ',';

    QStringList row;
    QString cell;
    bool inQ = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (inQ) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; ++i; }
                else inQ = false;
            } else cell += c;
        } else if (c == '"') inQ = true;
        else if (c == sep) { row << cell; cell.clear(); }
        else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            row << cell;
            cell.clear();
            t.append(row);
            row.clear();
        } else cell += c;
    }
    if (!cell.isEmpty() || !row.isEmpty()) { row << cell; t.append(row); }
    return t;
}

Table readTable(const QString& path, QString* error)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "xlsx" || ext == "xlsm") return readXlsx(path, error);
    if (ext == "csv" || ext == "txt") return readCsv(path, error);
    if (error) *error = "поддерживаются .xlsx и .csv (старый .xls сохраните в Excel как .xlsx)";
    return {};
}

PriceMapping guessPriceMapping(const Table& t)
{
    PriceMapping m;
    auto has = [](const QString& s, std::initializer_list<const char*> words) {
        const QString l = s.toLower();
        for (const char* w : words)
            if (l.contains(QString::fromUtf8(w))) return true;
        return false;
    };
    for (int r = 0; r < std::min<int>(t.size(), 30); ++r) {
        PriceMapping c;
        c.headerRow = r;
        for (int i = 0; i < t[r].size(); ++i) {
            const QString& s = t[r][i];
            if (c.colArticle < 0 && has(s, {"артикул", "арт.", "код", "article", "sku"})) c.colArticle = i;
            else if (c.colName < 0 && has(s, {"наименование", "название", "номенклатура", "товар", "name", "описание"})) c.colName = i;
            else if (c.colUnit < 0 && has(s, {"ед.", "ед ", "единица", "unit"}) && s.size() < 20) c.colUnit = i;
            else if (c.colPrice < 0 && has(s, {"цена", "стоимость", "price", "розн", "опт"})) c.colPrice = i;
        }
        if (c.colName >= 0 && c.colPrice >= 0) return c;
    }
    // Заголовков нет: текстовая колонка — наименование, числовая — цена
    m.headerRow = -1;
    if (!t.isEmpty()) {
        const QStringList& r0 = t.first();
        for (int i = 0; i < r0.size(); ++i) {
            double v;
            if (m.colPrice < 0 && parsePrice(r0[i], &v) && i > 0) m.colPrice = i;
            else if (m.colName < 0 && !parsePrice(r0[i], &v)) m.colName = i;
        }
    }
    return m;
}

bool parsePrice(const QString& s, double* value)
{
    QString x;
    for (const QChar c : s)
        if (c.isDigit() || c == ',' || c == '.' || c == '-') x += c;
    if (x.isEmpty()) return false;
    // «1.234,50» и «1,234.50»: последний разделитель — десятичный
    const int lc = x.lastIndexOf(','), ld = x.lastIndexOf('.');
    const int dec = std::max(lc, ld);
    if (dec >= 0) {
        QString intPart = x.left(dec), frac = x.mid(dec + 1);
        intPart.remove(',').remove('.');
        x = intPart + "." + frac;
    }
    bool ok = false;
    const double v = x.toDouble(&ok);
    if (ok && value) *value = v;
    return ok;
}

PriceMergeResult mergePrice(Library& lib, const Table& t, const PriceMapping& map, bool addNew, double multiplier)
{
    PriceMergeResult r;
    if (map.colName < 0 && map.colArticle < 0) return r;
    auto cell = [](const QStringList& row, int c) { return (c >= 0 && c < row.size()) ? row[c].trimmed() : QString(); };
    auto norm = [](QString s) { return s.simplified().toLower(); };
    for (int i = map.headerRow + 1; i < t.size(); ++i) {
        const QStringList& row = t[i];
        const QString article = cell(row, map.colArticle);
        const QString name = cell(row, map.colName);
        double price = 0;
        const bool hasPrice = parsePrice(cell(row, map.colPrice), &price);
        if ((article.isEmpty() && name.isEmpty()) || !hasPrice) { ++r.skipped; continue; }
        price = std::round(price * multiplier * 100) / 100;

        HardwareItem* found = nullptr;
        if (!article.isEmpty())
            for (auto& h : lib.hardware)
                if (!h.article.isEmpty() && norm(h.article) == norm(article)) { found = &h; break; }
        if (!found && !name.isEmpty())
            for (auto& h : lib.hardware)
                if (norm(h.name) == norm(name)) { found = &h; break; }
        if (found) {
            found->price = price;
            if (found->article.isEmpty()) found->article = article;
            const QString unit = cell(row, map.colUnit);
            if (!unit.isEmpty()) found->unit = unit;
            ++r.updated;
        } else if (addNew) {
            HardwareItem h;
            h.id = makeId("hw");
            h.name = name.isEmpty() ? article : name;
            h.article = article;
            h.price = price;
            const QString unit = cell(row, map.colUnit);
            h.unit = unit.isEmpty() ? QString("шт") : unit;
            lib.hardware.append(h);
            ++r.added;
        } else {
            ++r.skipped;
        }
    }
    return r;
}

} // namespace fc

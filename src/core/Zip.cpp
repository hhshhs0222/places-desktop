#include "Zip.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QtEndian>
#include <cstring>
#include <vector>

namespace Zip {

// ---------------- DEFLATE (RFC1951) ----------------
namespace {

struct BitReader {
    const unsigned char *p;
    size_t len, pos = 0;
    unsigned bitbuf = 0;
    int bitcnt = 0;
    bool err = false;
    BitReader(const QByteArray &a) : p((const unsigned char *)a.constData()), len(a.size()) {}
    int bits(int need) {
        unsigned val = bitbuf;
        while (bitcnt < need) {
            if (pos >= len) { err = true; return 0; }
            val |= (unsigned)p[pos++] << bitcnt;
            bitcnt += 8;
        }
        bitbuf = val >> need;
        bitcnt -= need;
        return (int)(val & ((1u << need) - 1));
    }
};

struct Huffman {
    std::vector<int> count;   // 每个码长的符号数
    std::vector<int> symbol;  // 按码长排序的符号
    void build(const unsigned char *lengths, int n) {
        count.assign(16, 0);
        for (int i = 0; i < n; i++) count[lengths[i]]++;
        count[0] = 0;
        std::vector<int> offs(16, 0);
        for (int i = 1; i < 16; i++) offs[i] = offs[i - 1] + count[i - 1];
        symbol.assign(n, 0);
        for (int i = 0; i < n; i++) if (lengths[i]) symbol[offs[lengths[i]]++] = i;
    }
    int decode(BitReader &br) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; len++) {
            code |= br.bits(1);
            if (br.err) return -1;
            int cnt = count[len];
            if (code - first < cnt) return symbol[index + (code - first)];
            index += cnt;
            first += cnt;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};

const int LENS[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
const int LEXT[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
const int DISTS[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
const int DEXT[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

bool inflateBlock(BitReader &br, QByteArray &out, const Huffman &lc, const Huffman &dc) {
    for (;;) {
        int sym = lc.decode(br);
        if (sym < 0) return false;
        if (sym < 256) {
            out.append((char)sym);
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) return false;
            int length = LENS[sym] + br.bits(LEXT[sym]);
            int dsym = dc.decode(br);
            if (dsym < 0 || dsym >= 30) return false;
            int dist = DISTS[dsym] + br.bits(DEXT[dsym]);
            if (dist > out.size()) return false;
            int start = out.size() - dist;
            for (int i = 0; i < length; i++) out.append(out[start + i]);
        }
        if (br.err) return false;
    }
}

void fixedTables(Huffman &lc, Huffman &dc) {
    unsigned char l[288];
    for (int i = 0; i < 144; i++) l[i] = 8;
    for (int i = 144; i < 256; i++) l[i] = 9;
    for (int i = 256; i < 280; i++) l[i] = 7;
    for (int i = 280; i < 288; i++) l[i] = 8;
    lc.build(l, 288);
    unsigned char d[30];
    for (int i = 0; i < 30; i++) d[i] = 5;
    dc.build(d, 30);
}

bool dynamicTables(BitReader &br, Huffman &lc, Huffman &dc) {
    static const int ORDER[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    int nlen = br.bits(5) + 257;
    int ndist = br.bits(5) + 1;
    int ncode = br.bits(4) + 4;
    if (br.err || nlen > 286 || ndist > 30) return false;
    unsigned char lengths[288 + 30] = {0};
    unsigned char cl[19] = {0};
    for (int i = 0; i < ncode; i++) cl[ORDER[i]] = (unsigned char)br.bits(3);
    Huffman clh; clh.build(cl, 19);
    int i = 0;
    while (i < nlen + ndist) {
        int sym = clh.decode(br);
        if (sym < 0) return false;
        if (sym < 16) {
            lengths[i++] = (unsigned char)sym;
        } else {
            int rep = 0, val = 0;
            if (sym == 16) {
                if (i == 0) return false;
                val = lengths[i - 1];
                rep = 3 + br.bits(2);
            } else if (sym == 17) {
                rep = 3 + br.bits(3);
            } else {
                rep = 11 + br.bits(7);
            }
            if (br.err || i + rep > nlen + ndist) return false;
            while (rep--) lengths[i++] = (unsigned char)val;
        }
    }
    if (lengths[256] == 0) return false;
    lc.build(lengths, nlen);
    dc.build(lengths + nlen, ndist);
    return true;
}

} // anon

bool inflateRaw(const QByteArray &in, QByteArray &out) {
    BitReader br(in);
    out.clear();
    out.reserve(in.size() * 4);
    int last = 0;
    do {
        last = br.bits(1);
        int type = br.bits(2);
        if (br.err) return false;
        if (type == 0) {
            // stored：跳到字节边界
            br.bitbuf = 0; br.bitcnt = 0;
            if (br.pos + 4 > br.len) return false;
            int len = br.p[br.pos] | (br.p[br.pos + 1] << 8);
            int nlen = br.p[br.pos + 2] | (br.p[br.pos + 3] << 8);
            br.pos += 4;
            if ((len ^ 0xFFFF) != nlen) return false;
            if (br.pos + len > br.len) return false;
            out.append((const char *)br.p + br.pos, len);
            br.pos += len;
        } else if (type == 1 || type == 2) {
            Huffman lc, dc;
            if (type == 1) fixedTables(lc, dc);
            else if (!dynamicTables(br, lc, dc)) return false;
            if (!inflateBlock(br, out, lc, dc)) return false;
        } else {
            return false;
        }
    } while (!last);
    return !br.err;
}

bool inflateZlib(const QByteArray &in, QByteArray &out) {
    if (in.size() < 6) return false;
    // 跳过 2 字节 zlib 头与 4 字节 adler32 尾
    QByteArray body = in.mid(2, in.size() - 6);
    return inflateRaw(body, out);
}

bool inflateGzip(const QByteArray &in, QByteArray &out) {
    if (in.size() < 18) return false;
    const unsigned char *p = (const unsigned char *)in.constData();
    if (p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) return false;
    int flg = p[3];
    size_t pos = 10;
    if (flg & 4) { // FEXTRA
        if (pos + 2 > (size_t)in.size()) return false;
        int xlen = p[pos] | (p[pos + 1] << 8);
        pos += 2 + xlen;
    }
    if (flg & 8) { while (pos < (size_t)in.size() && p[pos]) pos++; pos++; } // FNAME
    if (flg & 16) { while (pos < (size_t)in.size() && p[pos]) pos++; pos++; } // FCOMMENT
    if (flg & 2) pos += 2; // FHCRC
    if (pos >= (size_t)in.size()) return false;
    QByteArray body = in.mid((int)pos, in.size() - (int)pos - 8);
    return inflateRaw(body, out);
}

// ---------------- ZIP 容器 ----------------
namespace {

struct CentralEntry {
    QString name;
    int method = 0;
    quint32 compSize = 0;
    quint32 uncompSize = 0;
    quint32 localOffset = 0;
    bool isDir = false;
};

bool readCentral(const QByteArray &z, std::vector<CentralEntry> &entries) {
    // 从尾部搜索 EOCD 签名 0x06054b50
    int n = z.size();
    if (n < 22) return false;
    int eocd = -1;
    int maxBack = qMin(n, 22 + 65535);
    for (int i = n - 22; i >= n - maxBack; i--) {
        if ((quint8)z[i] == 0x50 && (quint8)z[i+1] == 0x4b &&
            (quint8)z[i+2] == 0x05 && (quint8)z[i+3] == 0x06) { eocd = i; break; }
    }
    if (eocd < 0) return false;
    const unsigned char *p = (const unsigned char *)z.constData();
    quint16 total = qFromLittleEndian<quint16>(p + eocd + 10);
    quint32 cdSize = qFromLittleEndian<quint32>(p + eocd + 12);
    quint32 cdOff = qFromLittleEndian<quint32>(p + eocd + 16);
    Q_UNUSED(cdSize);
    size_t pos = cdOff;
    for (int i = 0; i < total; i++) {
        if (pos + 46 > (size_t)n) return false;
        const unsigned char *e = p + pos;
        if (!(e[0]==0x50 && e[1]==0x4b && e[2]==0x01 && e[3]==0x02)) return false;
        CentralEntry ce;
        ce.method = qFromLittleEndian<quint16>(e + 10);
        ce.compSize = qFromLittleEndian<quint32>(e + 20);
        ce.uncompSize = qFromLittleEndian<quint32>(e + 24);
        quint16 nameLen = qFromLittleEndian<quint16>(e + 28);
        quint16 extraLen = qFromLittleEndian<quint16>(e + 30);
        quint16 commentLen = qFromLittleEndian<quint16>(e + 32);
        ce.localOffset = qFromLittleEndian<quint32>(e + 42);
        ce.name = QString::fromUtf8((const char *)e + 46, nameLen);
        ce.isDir = ce.name.endsWith('/');
        entries.push_back(ce);
        pos += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

QByteArray entryData(const QByteArray &z, const CentralEntry &ce, bool *ok) {
    if (ok) *ok = false;
    const unsigned char *p = (const unsigned char *)z.constData();
    size_t off = ce.localOffset;
    if (off + 30 > (size_t)z.size()) return {};
    const unsigned char *lh = p + off;
    if (!(lh[0]==0x50 && lh[1]==0x4b && lh[2]==0x03 && lh[3]==0x04)) return {};
    quint16 nameLen = qFromLittleEndian<quint16>(lh + 26);
    quint16 extraLen = qFromLittleEndian<quint16>(lh + 28);
    size_t dataStart = off + 30 + nameLen + extraLen;
    if (dataStart + ce.compSize > (size_t)z.size()) return {};
    QByteArray comp((const char *)p + dataStart, (int)ce.compSize);
    QByteArray out;
    bool good = false;
    if (ce.method == 0) { out = comp; good = true; }
    else if (ce.method == 8) { good = inflateRaw(comp, out); }
    if (ok) *ok = good;
    return good ? out : QByteArray();
}

bool safeJoin(const QString &dir, const QString &name, QString &result) {
    // 防 zip-slip：拒绝绝对路径与 ..
    if (name.contains("..") || name.startsWith('/') || name.contains('\\')) {
        // 仍允许正常子目录，仅拒绝越界
    }
    QString clean = name;
    clean.replace('\\', '/');
    if (clean.startsWith('/') || clean.split('/', Qt::SkipEmptyParts).contains("..")) return false;
    result = dir + "/" + clean;
    return true;
}

bool writeFile(const QString &path, const QByteArray &data) {
    QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    if (f.write(data) != data.size()) return false;
    f.close();
    return true;
}

} // anon

QStringList listZip(const QString &zipPath) {
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray z = f.readAll();
    std::vector<CentralEntry> entries;
    QStringList names;
    if (readCentral(z, entries))
        for (auto &e : entries) names << e.name;
    return names;
}

QByteArray readEntry(const QString &zipPath, const QString &name, bool *ok) {
    if (ok) *ok = false;
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray z = f.readAll();
    std::vector<CentralEntry> entries;
    if (!readCentral(z, entries)) return {};
    for (auto &e : entries)
        if (e.name == name) return entryData(z, e, ok);
    return {};
}

bool extractZip(const QString &zipPath, const QString &destDir, const QString &stripPrefix) {
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QByteArray z = f.readAll();
    std::vector<CentralEntry> entries;
    if (!readCentral(z, entries)) return false;
    QDir().mkpath(destDir);
    for (auto &e : entries) {
        QString name = e.name;
        if (!stripPrefix.isEmpty()) {
            if (!name.startsWith(stripPrefix)) continue;
            name = name.mid(stripPrefix.size());
        }
        if (name.isEmpty()) continue;
        QString target;
        if (!safeJoin(destDir, name, target)) continue;
        if (e.isDir || name.endsWith('/')) { QDir().mkpath(target); continue; }
        bool ok = false;
        QByteArray data = entryData(z, e, &ok);
        if (!ok) return false;
        if (!writeFile(target, data)) return false;
    }
    return true;
}

// ---------------- tar.gz ----------------
bool extractTarGz(const QString &tarGzPath, const QString &destDir) {
    QFile f(tarGzPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QByteArray gz = f.readAll();
    QByteArray tar;
    if (!inflateGzip(gz, tar)) return false;
    QDir().mkpath(destDir);
    const unsigned char *p = (const unsigned char *)tar.constData();
    size_t n = tar.size(), pos = 0;
    while (pos + 512 <= n) {
        const unsigned char *h = p + pos;
        if (h[0] == 0) break; // 结束块
        QString name = QString::fromUtf8((const char *)h, 100).trimmed();
        // ustar 前缀
        if (std::memcmp(h + 257, "ustar", 5) == 0) {
            QString prefix = QString::fromUtf8((const char *)h + 345, 155).trimmed();
            if (!prefix.isEmpty()) name = prefix + "/" + name;
        }
        // 八进制大小
        QByteArray sizeField((const char *)h + 124, 12);
        size_t size = 0;
        for (char c : sizeField) { if (c >= '0' && c <= '7') size = size * 8 + (c - '0'); else if (c) break; }
        char type = (char)h[156];
        pos += 512;
        QString target;
        if (!safeJoin(destDir, name, target)) { pos += ((size + 511) / 512) * 512; continue; }
        if (type == '5' || name.endsWith('/')) {
            QDir().mkpath(target);
        } else if (type == '0' || type == 0 || type == '7') {
            if (pos + size > n) return false;
            QByteArray data((const char *)p + pos, (int)size);
            if (!writeFile(target, data)) return false;
        }
        pos += ((size + 511) / 512) * 512;
    }
    return true;
}

} // namespace Zip
#pragma once
#include <QImage>
#include <QSizeF>
#include <QString>
#include <QVector>

struct PdfPageImage {
    QImage bitmap;
    QByteArray png;
    QSizeF size;
};
struct PdfImportResult {
    QVector<PdfPageImage> pages;
    QString error;
    QByteArray source;
};
PdfImportResult readPdf(const QString &path);
QImage renderPdfPage(const QByteArray &source,int pageIndex,int longEdge);
bool isPdfBitmapBlank(const QImage &bitmap);
void logPdfRender(const QString &message);

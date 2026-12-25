#include "pdfimport.h"
#include <QFile>
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryFile>
#include <QProcess>
#include <QDebug>
#include <QStandardPaths>
#include <QMutex>
#include <QDateTime>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <algorithm>
#include <cmath>

using namespace winrt;
using namespace Windows::Storage::Streams;
using namespace Windows::Data::Pdf;

void logPdfRender(const QString &message) {
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    const QString folder=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if(folder.isEmpty()||!QDir().mkpath(folder)) return;
    QFile log(folder+"/renderer.log");
    const auto mode=log.size()>2*1024*1024 ? QIODevice::WriteOnly|QIODevice::Truncate : QIODevice::WriteOnly|QIODevice::Append;
    if(log.open(mode|QIODevice::Text)) log.write((QDateTime::currentDateTime().toString(Qt::ISODate)+" "+message+"\n").toUtf8());
}
bool isPdfBitmapBlank(const QImage &bitmap) {
    if(bitmap.isNull()) return true;
    const auto image=bitmap.convertToFormat(QImage::Format_ARGB32);
    for(int y=0;y<image.height();++y) {
        const auto *pixels=reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for(int x=0;x<image.width();++x) {
            const QRgb c=pixels[x];
            if(qAlpha(c)>24 && (qRed(c)<250||qGreen(c)<250||qBlue(c)<250)) return false;
        }
    }
    return true;
}
namespace {
struct Apartment {
    Apartment(){init_apartment(apartment_type::multi_threaded);}
    ~Apartment(){uninit_apartment();}
};
struct RenderedPage {
    QImage bitmap;
    QByteArray png;
    QString error;
};
QString nativeError(const hresult_error &e) {
    return QStringLiteral("HRESULT 0x%1: %2").arg(quint32(e.code().value),8,16,QLatin1Char('0')).arg(QString::fromStdWString(e.message().c_str()));
}
PdfDocument openDocument(const QByteArray &source) {
    InMemoryRandomAccessStream input;
    DataWriter writer(input.GetOutputStreamAt(0));
    const auto *bytes=reinterpret_cast<const uint8_t*>(source.constData());
    writer.WriteBytes(array_view<const uint8_t>(bytes,bytes+source.size()));
    writer.StoreAsync().get();writer.FlushAsync().get();writer.DetachStream();
    input.Seek(0);
    return PdfDocument::LoadFromStreamAsync(input).get();
}
RenderedPage decodePng(QByteArray png) {
    QImage image=QImage::fromData(png,"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if(image.isNull()) return {{},{},QStringLiteral("PNG страницы не декодируется.")};
    image.setDevicePixelRatio(1);
    return {std::move(image),std::move(png),{}};
}
RenderedPage renderNative(PdfPage const &page,uint32_t width,uint32_t height) {
    try {
        PdfPageRenderOptions options;
        options.DestinationWidth(width);options.DestinationHeight(height);
        options.BitmapEncoderId(Windows::Graphics::Imaging::BitmapEncoder::PngEncoderId());
        InMemoryRandomAccessStream stream;
        page.RenderToStreamAsync(stream,options).get();
        if(!stream.Size()||stream.Size()>96LL*1024*1024) return {{},{},QStringLiteral("Windows PDF вернул пустой или слишком большой поток.")};
        QByteArray png(qsizetype(stream.Size()),Qt::Uninitialized);
        DataReader reader(stream.GetInputStreamAt(0));
        if(reader.LoadAsync(uint32_t(png.size())).get()!=uint32_t(png.size())) return {{},{},QStringLiteral("Не удалось прочитать поток Windows PDF.")};
        auto *begin=reinterpret_cast<uint8_t*>(png.data());
        reader.ReadBytes(array_view<uint8_t>(begin,begin+png.size()));
        return decodePng(std::move(png));
    } catch (const hresult_error &e) {return {{},{},nativeError(e)};}
}
RenderedPage renderPoppler(const QByteArray &source,int pageIndex,uint32_t longEdge) {
    const QString tools=QCoreApplication::applicationDirPath()+"/pdf-tools";
    const QString executable=tools+"/bin/pdftoppm.exe";
    if(!QFile::exists(executable)) return {{},{},QStringLiteral("Резервный рендерер Poppler не найден.")};
    QTemporaryFile file(QDir::tempPath()+"/whiteboard-pdf-XXXXXX.pdf");
    if(!file.open()||file.write(source)!=source.size()||!file.flush()) return {{},{},QStringLiteral("Не удалось подготовить PDF для Poppler.")};
    file.close();
    QProcess process;
    auto environment=QProcessEnvironment::systemEnvironment();
    environment.insert("FONTCONFIG_PATH",QDir::toNativeSeparators(tools+"/etc/fonts"));
    environment.insert("FONTCONFIG_FILE",QDir::toNativeSeparators(tools+"/etc/fonts/fonts.conf"));
    environment.insert("PATH",QDir::toNativeSeparators(tools+"/bin")+";"+environment.value("PATH"));
    process.setProcessEnvironment(environment);
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=0x08000000;}); // CREATE_NO_WINDOW
#endif
    const QString number=QString::number(pageIndex+1);
    process.start(executable,{"-f",number,"-l",number,"-singlefile","-cropbox","-scale-to",QString::number(longEdge),"-png",file.fileName()});
    if(!process.waitForStarted(5000)) return {{},{},process.errorString()};
    if(!process.waitForFinished(45000)) {process.kill();process.waitForFinished(5000);return {{},{},QStringLiteral("Poppler не завершил рендеринг за 45 секунд.")};}
    const QByteArray diagnostics=process.readAllStandardError();
    if(!diagnostics.isEmpty()) qInfo().noquote()<<"Poppler page"<<pageIndex+1<<QString::fromLocal8Bit(diagnostics.left(1500)).trimmed();
    if(process.exitStatus()!=QProcess::NormalExit||process.exitCode()!=0) return {{},{},QStringLiteral("Poppler завершился с кодом %1: %2").arg(process.exitCode()).arg(QString::fromLocal8Bit(diagnostics.left(500)).trimmed())};
    return decodePng(process.readAllStandardOutput());
}
RenderedPage renderPage(PdfPage const &page,const QByteArray &source,int index,uint32_t width,uint32_t height) {
    auto native=renderNative(page,width,height);
    if(!native.bitmap.isNull()&&!isPdfBitmapBlank(native.bitmap)) return native;
    // Figma и некоторые Type 3 шрифты дают белый bitmap без ошибки в Windows PDF.
    const QString reason=native.error.isEmpty()?QStringLiteral("Windows PDF вернул белую страницу"):native.error;
    const QString fallbackMessage=QStringLiteral("Страница %1: %2 — резервный Poppler.").arg(index+1).arg(reason);
    logPdfRender(fallbackMessage);qWarning().noquote()<<fallbackMessage;
    auto alternative=renderPoppler(source,index,std::max(width,height));
    if(!alternative.bitmap.isNull()) {
        const bool blank=isPdfBitmapBlank(alternative.bitmap);
        logPdfRender(QStringLiteral("Страница %1: Poppler %2×%3, пустая: %4").arg(index+1).arg(alternative.bitmap.width()).arg(alternative.bitmap.height()).arg(blank?"да":"нет"));
        qInfo()<<"PDF page"<<index+1<<"Poppler rendered"<<alternative.bitmap.size()<<"blank:"<<blank;
        return alternative;
    }
    const QString failure=QStringLiteral("Страница %1: %2. Poppler: %3").arg(index+1).arg(reason,alternative.error);
    logPdfRender(failure);return {{},{},failure};
}
}
PdfImportResult readPdf(const QString &path) {
    constexpr qint64 maxPixels=64LL*1024*1024;
    constexpr qint64 maxEncodedBytes=150LL*1024*1024;
    try {
        Apartment apartment;
        QFile input(path);
        if(!input.open(QIODevice::ReadOnly)||input.size()>96LL*1024*1024) return {{},QStringLiteral("PDF слишком большой или недоступен.")};
        const QByteArray source=input.readAll();
        auto document=openDocument(source);
        const auto count=document.PageCount();
        if(!count || count>300) return {{},QStringLiteral("Поддерживаются PDF от 1 до 300 страниц.")};
        PdfImportResult result;
        result.source=source;
        qint64 encodedBytes=source.size();
        const double pixelsPerPage=double(maxPixels)/count;
        for(uint32_t i=0;i<count;++i) {
            auto page=document.GetPage(i);
            auto size=page.Size();
            if(!std::isfinite(size.Width)||!std::isfinite(size.Height)||size.Width<=0||size.Height<=0)
                return {{},QStringLiteral("Некорректный размер страницы PDF %1.").arg(i+1)};
            const double scale=std::min({2.0,4096.0/std::max(size.Width,size.Height),std::sqrt(pixelsPerPage/(double(size.Width)*size.Height))});
            auto rendered=renderPage(page,source,int(i),std::max(1u,uint32_t(std::floor(size.Width*scale))),std::max(1u,uint32_t(std::floor(size.Height*scale))));
            if(rendered.bitmap.isNull()) {qWarning().noquote()<<rendered.error;return {{},rendered.error};}
            if(rendered.png.size()>maxEncodedBytes-encodedBytes) return {{},QStringLiteral("PDF слишком большой для локальной доски.")};
            encodedBytes+=rendered.png.size();
            result.pages.append({std::move(rendered.bitmap),std::move(rendered.png),QSizeF(size.Width,size.Height)});
            page.Close();
        }
        return result;
    } catch (const hresult_error &e) {
        const QString error=nativeError(e);logPdfRender(error);qWarning().noquote()<<"PDF load failed:"<<error;
        return {{},QStringLiteral("Не удалось открыть PDF: %1").arg(error)};
    } catch (...) {
        qWarning()<<"PDF load failed: unexpected error";
        return {{},QStringLiteral("Не удалось загрузить страницы PDF.")};
    }
}
QImage renderPdfPage(const QByteArray &source,int pageIndex,int longEdge) {
    try {
        Apartment apartment;
        auto document=openDocument(source);
        if(pageIndex<0||uint32_t(pageIndex)>=document.PageCount()) return {};
        auto page=document.GetPage(uint32_t(pageIndex));
        auto size=page.Size();
        if(size.Width<=0||size.Height<=0) return {};
        const double scale=double(std::clamp(longEdge,256,4096))/std::max(size.Width,size.Height);
        auto rendered=renderPage(page,source,pageIndex,std::max(1u,uint32_t(std::round(size.Width*scale))),std::max(1u,uint32_t(std::round(size.Height*scale))));
        page.Close();
        if(rendered.bitmap.isNull()) qWarning().noquote()<<"PDF zoom render:"<<rendered.error;
        return rendered.bitmap;
    } catch (const hresult_error &e) {qWarning().noquote()<<"PDF zoom render:"<<nativeError(e);return {};}
    catch (...) {qWarning()<<"PDF zoom render: unexpected error";return {};}
}

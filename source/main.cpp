#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QEventLoop>
#include <QMouseEvent>
#include <QCursor>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QLineF>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QTemporaryDir>
#include <QSettings>
#include <QIcon>
#include "canvas.h"
#include "pdfimport.h"
#include <QPdfWriter>
#include <QPainter>
#include <QDebug>
#include <future>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// The Qt GUI test hook delivers mouse events through the window system.
QT_BEGIN_NAMESPACE
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *, const QPointF &, const QPointF &,
                                      Qt::MouseButtons, Qt::MouseButton, QEvent::Type, Qt::KeyboardModifiers, int);
QT_END_NAMESPACE

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("WHITEBOARD");
    app.setApplicationDisplayName("Whiteboard");
    app.setOrganizationName("WHITEBOARD");
    app.setApplicationVersion("0.5.2");
    // Один ICO используется для окна и значка exe.
    app.setWindowIcon(QIcon(":/branding/whiteboard.ico"));
    const auto probeArgs=app.arguments();
    const int probeIndex=probeArgs.indexOf("--probe-pdf");
    if(probeIndex>=0 && probeIndex+2<probeArgs.size()) {
        const QString file=probeArgs[probeIndex+1];
        auto result=std::async(std::launch::async,[&]{return readPdf(file);}).get();
        if(!result.error.isEmpty()||result.pages.isEmpty()) {qWarning()<<result.error;return 145;}
        qInfo()<<"PDF pages:"<<result.pages.size();
        for(int i=0;i<result.pages.size();++i) {
            const auto &image=result.pages[i].bitmap;
            qint64 ink=0;
            for(int y=0;y<image.height();++y) for(int x=0;x<image.width();++x) {
                const auto c=image.pixelColor(x,y);
                if(c.alpha()>32 && (c.red()<235||c.green()<235||c.blue()<235)) ++ink;
            }
            qInfo()<<"Page"<<i+1<<image.size()<<"non-white pixels:"<<ink;
        }
        if(!result.pages.first().bitmap.save(probeArgs[probeIndex+2])) return 146;
        return 0;
    }
    QQuickStyle::setStyle("Material");
    qmlRegisterType<Canvas>("Whiteboard", 1, 0, "BoardCanvas");
    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    if(auto window=qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
        window->setIcon(app.windowIcon());
#ifdef Q_OS_WIN
        // Qt добавляет имя приложения к заголовку Windows. Устанавливаем готовый заголовок целиком.
        const auto updateNativeTitle=[window](const QString &title) {
            SetWindowTextW(reinterpret_cast<HWND>(window->winId()),reinterpret_cast<LPCWSTR>(title.utf16()));
        };
        QObject::connect(window,&QWindow::windowTitleChanged,window,updateNativeTitle);
        updateNativeTitle(window->title());
#endif
    }
    if(!app.arguments().contains("--self-test")) {
        QSettings settings;
        // Имя поменялось, настройки старой версии подхватим один раз.
        QSettings legacy("Listen","Listen");
        auto root=engine.rootObjects().first();
        const auto mode=settings.value("theme/mode",legacy.value("theme/mode","system")).toString();
        if(mode=="system"||mode=="light"||mode=="dark") root->setProperty("themeMode",mode);
        const QColor seed(settings.value("theme/seed",legacy.value("theme/seed","#6750A4")).toString());
        if(seed.isValid()) root->setProperty("themeSeed",seed);
        QObject::connect(&app,&QGuiApplication::aboutToQuit,&app,[root] {
            QSettings storage;
            storage.setValue("theme/mode",root->property("themeMode").toString());
            storage.setValue("theme/seed",root->property("themeSeed").value<QColor>().name());
        });
    }
    if (app.arguments().contains("--self-test")) {
        QTimer::singleShot(600, &app, [&] {
            auto window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            auto canvas = window ? window->findChild<Canvas*>() : nullptr;
            if (!canvas) { app.exit(2); return; }
            if (app.applicationName()!="WHITEBOARD" || app.windowIcon().isNull() || window->icon().isNull() || window->title()!="Whiteboard") {app.exit(88);return;}
            window->setProperty("currentFile",QUrl::fromLocalFile("C:/tmp/Доска 50%.listen"));
            const QString projectTitle=QStringLiteral("Whiteboard — Доска 50%.listen");
            if(window->title()!=projectTitle){app.exit(172);return;}
#ifdef Q_OS_WIN
            wchar_t nativeTitle[256]{};
            GetWindowTextW(reinterpret_cast<HWND>(window->winId()),nativeTitle,256);
            if(QString::fromWCharArray(nativeTitle)!=projectTitle){app.exit(173);return;}
#endif
            window->setProperty("currentFile",QUrl());
            auto boardTitle=window->findChild<QObject*>("boardTitle");
            auto fileButton=window->findChild<QObject*>("fileButton");
            auto fileMenu=window->findChild<QObject*>("fileMenu");
            auto fileCreate=window->findChild<QObject*>("fileCreateItem");
            auto fileOpen=window->findChild<QObject*>("fileOpenItem");
            auto fileSave=window->findChild<QObject*>("fileSaveItem");
            auto newBoardDialog=window->findChild<QObject*>("newBoardDialog");
            if(boardTitle||!fileButton||!fileMenu||
                !fileCreate||!fileOpen||!fileSave||!newBoardDialog){app.exit(89);return;}
            if(fileCreate->property("text").toString()!="Создать"||fileOpen->property("text").toString()!="Открыть"||
                fileSave->property("text").toString()!="Сохранить"){app.exit(90);return;}
            QMetaObject::invokeMethod(fileButton,"clicked");
            if(!fileMenu->property("visible").toBool()){app.exit(91);return;}
            QMetaObject::invokeMethod(fileCreate,"triggered");
            QMetaObject::invokeMethod(fileMenu,"close");
            if(!newBoardDialog->property("visible").toBool()){app.exit(92);return;}
            auto newActions=window->findChild<QQuickItem*>("newBoardActions");
            auto newFooter=window->findChild<QQuickItem*>("newBoardFooter");
            auto newCancel=window->findChild<QQuickItem*>("newBoardCancel");
            auto newCreate=window->findChild<QQuickItem*>("newBoardCreate");
            if(!newActions||!newFooter||!newCancel||!newCreate){app.exit(147);return;}
            QMetaObject::invokeMethod(newBoardDialog,"reject");
            auto shapeButton=window->findChild<QObject*>("shapesButton");
            auto shapeMenu=window->findChild<QObject*>("shapeMenu");
            auto rectangleItem=window->findChild<QObject*>("rectangleMenuItem");
            auto ellipseItem=window->findChild<QObject*>("ellipseMenuItem");
            if (!shapeButton || !shapeMenu || !rectangleItem || !ellipseItem ||
                !QFile::exists(":/icons/category.svg") || !QFile::exists(":/fonts/Roboto.ttf")) {app.exit(16);return;}
            QMetaObject::invokeMethod(shapeButton,"clicked");
            if (!shapeMenu->property("visible").toBool()) {app.exit(17);return;}
            QMetaObject::invokeMethod(rectangleItem,"triggered");
            if (canvas->tool()!="rect") {app.exit(18);return;}
            QMetaObject::invokeMethod(ellipseItem,"triggered");
            if (canvas->tool()!="ellipse") {app.exit(19);return;}
            QMetaObject::invokeMethod(shapeMenu,"close");
            auto markerButton=window->findChild<QObject*>("markerButton");
            auto markerPopup=window->findChild<QObject*>("markerPopup");
            auto eraserAction=window->findChild<QObject*>("eraserAction");
            auto lassoAction=window->findChild<QObject*>("lassoAction");
            if(!markerButton||!markerPopup||!eraserAction||!lassoAction||
                !QFile::exists(":/icons/pen_nib.svg")||!QFile::exists(":/icons/ink_eraser.svg")) {app.exit(24);return;}
            QMetaObject::invokeMethod(markerButton,"clicked");
            if(!markerPopup->property("visible").toBool() || canvas->tool()!="pen" || markerPopup->property("width").toDouble()>60) {app.exit(25);return;}
            const QCursor penCursor=canvas->cursor();
            const QImage penImage=penCursor.pixmap().toImage();
            if(penCursor.shape()!=Qt::BitmapCursor || penImage.isNull() || penCursor.hotSpot()!=QPoint(12,3) ||
                penImage.pixelColor(penCursor.hotSpot()).alpha()!=255 ||
                penImage.pixelColor(penCursor.hotSpot()).lightness()>128){app.exit(122);return;}
            QKeyEvent spaceDown(QEvent::KeyPress,Qt::Key_Space,Qt::NoModifier);
            QKeyEvent spaceUp(QEvent::KeyRelease,Qt::Key_Space,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&spaceDown);
            if(canvas->cursor().shape()!=Qt::OpenHandCursor){app.exit(123);return;}
            QCoreApplication::sendEvent(canvas,&spaceUp);
            if(canvas->cursor().shape()!=Qt::BitmapCursor || canvas->cursor().hotSpot()!=penCursor.hotSpot()){app.exit(124);return;}
            QMetaObject::invokeMethod(eraserAction,"clicked");
            if(canvas->tool()!="eraser" || markerButton->property("symbolName")!="ink_eraser" || canvas->cursor().shape()!=Qt::CrossCursor) {app.exit(26);return;}
            QMetaObject::invokeMethod(markerButton,"clicked");
            if(canvas->tool()!="pen") {app.exit(97);return;}
            QMetaObject::invokeMethod(lassoAction,"clicked");
            if(canvas->tool()!="lasso") {app.exit(27);return;}
            auto colorDialog=window->findChild<QObject*>("inspectorColorPopup");
            if(!colorDialog || !QMetaObject::invokeMethod(colorDialog,"openForPen",Q_ARG(QVariant,QVariant(1))) ||
                !colorDialog->property("visible").toBool()) {app.exit(43);return;}
            if(!QMetaObject::invokeMethod(colorDialog,"setHex",Q_ARG(QVariant,QVariant("#ABCDEF")),Q_ARG(QVariant,QVariant(true)))) {app.exit(44);return;}
            QMetaObject::invokeMethod(colorDialog,"applyColor");
            if(canvas->activeMarkerSlot()!=1 || canvas->markerColor()!=QColor("#ABCDEF")) {app.exit(45);return;}
            QMetaObject::invokeMethod(colorDialog,"openForPen",Q_ARG(QVariant,QVariant(-2)));
            QMetaObject::invokeMethod(colorDialog,"applyPreset",Q_ARG(QVariant,QVariant("#B13E54")));
            if(canvas->rightPenColor()!=QColor("#B13E54")||canvas->markerColor()!=QColor("#ABCDEF")){app.exit(158);return;}
            window->setProperty("themeMode","dark");
            if (!canvas->dark() || canvas->selectionColor()!=QColor("#CFBDFE")) {app.exit(20);return;}
            auto theme=window->findChild<QObject*>("materialTheme");
            auto heading=window->findChild<QObject*>("welcomeHeading");
            if (!theme || !heading || theme->property("contentOnSurface").value<QColor>()!=QColor("#E6E0E9") ||
                heading->property("color").value<QColor>()!=QColor("#E6E0E9")) {app.exit(22);return;}
            window->setProperty("themeMode","light");
            if (canvas->dark() || canvas->selectionColor()!=QColor("#65558F")) {app.exit(21);return;}
            if (heading->property("color").value<QColor>()!=QColor("#1D1B20")) {app.exit(23);return;}
            auto themeButton=window->findChild<QObject*>("themeButton");
            auto themeMenu=window->findChild<QObject*>("themeMenu");
            auto themeDialog=window->findChild<QObject*>("inspectorColorPopup");
            if(!themeButton||!themeMenu||!themeDialog){app.exit(64);return;}
            QImage rainbow(":/icons/rainbow-wheel.svg");
            if(rainbow.isNull()||rainbow.width()<24||rainbow.pixelColor(16,5).alpha()==0||
                rainbow.pixelColor(16,5)==rainbow.pixelColor(16,27)){app.exit(87);return;}
            QMetaObject::invokeMethod(themeButton,"clicked");
            if(!themeMenu->property("visible").toBool()){app.exit(65);return;}
            if(!QMetaObject::invokeMethod(themeMenu,"selectPreset",Q_ARG(QVariant,QVariant(1)))){app.exit(66);return;}
            if(window->property("themeSeed").value<QColor>()!=QColor("#4387E3")||canvas->selectionColor()!=QColor("#3F5F90")){app.exit(66);return;}
            QMetaObject::invokeMethod(themeMenu,"openCustomColor");
            if(!themeDialog->property("visible").toBool() ||
               !themeDialog->property("editingTheme").toBool() ||
               !QMetaObject::invokeMethod(themeDialog,"setHex",Q_ARG(QVariant,QVariant("#00AA77")),Q_ARG(QVariant,QVariant(true)))){app.exit(67);return;}
            auto themeCancel=window->findChild<QObject*>("themeColorCancel");
            auto themeApply=window->findChild<QObject*>("themeColorApply");
            if(!themeCancel||!themeApply){app.exit(167);return;}
            QMetaObject::invokeMethod(themeCancel,"clicked");
            if(window->property("themeSeed").value<QColor>()!=QColor("#4387E3")){app.exit(168);return;}
            QMetaObject::invokeMethod(themeMenu,"openCustomColor");
            QMetaObject::invokeMethod(themeDialog,"setHex",Q_ARG(QVariant,QVariant("#00AA77")),Q_ARG(QVariant,QVariant(true)));
            QMetaObject::invokeMethod(themeApply,"clicked");
            if(window->property("themeSeed").value<QColor>()!=QColor("#00AA77")||canvas->selectionColor()==QColor("#3F5F90")){app.exit(68);return;}
            window->setProperty("themeSeed",QColor("#6750A4"));
            auto drag = [&](QPointF start, QPointF end, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
                QMouseEvent down(QEvent::MouseButtonPress, start, start, Qt::LeftButton, Qt::LeftButton, modifiers);
                QMouseEvent move(QEvent::MouseMove, end, end, Qt::NoButton, Qt::LeftButton, modifiers);
                QMouseEvent up(QEvent::MouseButtonRelease, end, end, Qt::LeftButton, Qt::NoButton, modifiers);
                QCoreApplication::sendEvent(canvas, &down);
                QCoreApplication::sendEvent(canvas, &move);
                QCoreApplication::sendEvent(canvas, &up);
            };
            if (!canvas->showWelcome()) { app.exit(8); return; }
            canvas->setTool("hand"); drag({350,250},{410,300});
            if (canvas->showWelcome()) { app.exit(9); return; }
            canvas->newBoard();
            canvas->setTool("rect"); drag({360,220},{570,350});
            if (canvas->selected()) { app.exit(10); return; }
            canvas->setObjectInk(QColor("#BCE5CC"));
            canvas->setTool("ellipse"); drag({640,220},{800,350});
            canvas->setTool("arrow"); drag({460,285},{460,285}); drag({720,285},{720,285});
            canvas->setTool("pen"); drag({360,440},{580,470});
            if (canvas->count() != 4 || canvas->selected()) { app.exit(3); return; }
            canvas->undo(); if (canvas->count() != 3) { app.exit(4); return; }
            canvas->redo(); if (canvas->count() != 4) { app.exit(5); return; }
            canvas->setTool("note");
            if(canvas->tool()=="note"){app.exit(169);return;}
            canvas->setTool("text");
            canvas->setObjectInk(QColor("#B13E54"));
            drag({330,520},{550,590});
            auto editor=window->findChild<QObject*>("inlineEditor");
            auto field=window->findChild<QObject*>("canvasTextEdit");
            if (!editor || !field || !editor->property("visible").toBool() || canvas->selectedKind()!="text") { app.exit(11); return; }
            field->setProperty("text","Свободный текст\nс новой строкой");
            canvas->setObjectInk(QColor("#455FA7"));
            canvas->setTool("select");
            if (editor->property("visible").toBool() || canvas->selectedText()!="Свободный текст\nс новой строкой" || canvas->selectedColor()!=QColor("#455FA7")) { app.exit(12); return; }
            drag({550,590},{680,650},Qt::ShiftModifier);
            canvas->setTool("text");
            drag({380,120},{380,120});
            canvas->setTool("select");
            if (canvas->count()!=5) { app.exit(13); return; }
            auto path = QDir::current().filePath("whiteboard-selftest.listen");
            auto url = QUrl::fromLocalFile(path);
            if (!canvas->save(url)) { app.exit(6); return; }
            QFile saved(path);
            if (!saved.open(QIODevice::ReadOnly)) { app.exit(14); return; }
            auto savedBoardData=QJsonDocument::fromJson(saved.readAll()).object();
            auto savedObjects=savedBoardData.value("objects").toArray();
            saved.close();
            auto textObject=savedObjects.last().toObject();
            auto textRect=textObject.value("rect").toArray();
            if (textObject.value("kind").toString()!="text" || textRect.size()!=4 || textRect[2].toDouble()<340 || textRect[3].toDouble()<120 || QColor(textObject.value("color").toString())!=QColor("#455FA7")) { app.exit(15); return; }
            // Legacy boards can still contain sticky notes.
            savedObjects.append(QJsonObject{{"kind","note"},{"rect",QJsonArray{630,420,192,144}},{"color","#F8DD82"},{"text","Старый стикер"}});
            savedBoardData["objects"]=savedObjects;
            if(!saved.open(QIODevice::WriteOnly|QIODevice::Truncate)){app.exit(170);return;}
            saved.write(QJsonDocument(savedBoardData).toJson());saved.close();
            canvas->newBoard(); if (!canvas->load(url) || canvas->count() != 6) { app.exit(7); return; }
            canvas->setTool("select");drag({700,500},{700,500});
            if(canvas->selectedKind()!="note"||canvas->selectedText()!="Старый стикер"){app.exit(171);return;}
            canvas->newBoard();
            canvas->setTool("rect");drag({220,180},{320,240});
            canvas->setTool("select");drag({270,210},{270,210});
            drag({320,240},{420,260});
            auto ratioRect=canvas->selectionScreenRect();
            if(std::abs(ratioRect.width()/ratioRect.height()-100.0/60)>0.001){app.exit(175);return;}
            drag(ratioRect.bottomRight(),{390,310},Qt::ShiftModifier);
            if(canvas->selectionScreenRect()!=QRectF(220,180,170,130)){app.exit(176);return;}
            canvas->newBoard();
            canvas->setTool("pen");drag({250,180},{400,240},Qt::AltModifier);
            if(canvas->count()||canvas->canUndo()||canvas->dirty()){app.exit(177);return;}
            if(!canvas->isLocalBoardFile(url)||canvas->isLocalBoardFile(QUrl("https://example.com/board.listen"))){app.exit(178);return;}
            QMimeData boardMime;boardMime.setUrls({url});
            const QPoint dropPoint=canvas->mapToScene({500,300}).toPoint();
            QDragEnterEvent boardEnter(dropPoint,Qt::CopyAction|Qt::MoveAction,&boardMime,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(window,&boardEnter);
            QDropEvent boardDrop(dropPoint,Qt::CopyAction|Qt::MoveAction,&boardMime,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(window,&boardDrop);
            if(!boardEnter.isAccepted()||!boardDrop.isAccepted()||boardDrop.dropAction()!=Qt::CopyAction||canvas->count()!=6||window->property("currentFile").toUrl()!=url){app.exit(179);return;}
            canvas->setTool("rect");drag({100,100},{150,150});
            QMetaObject::invokeMethod(window,"requestOpenBoard",Q_ARG(QVariant,QVariant(url)));
            auto dropConfirm=window->findChild<QObject*>("closeBoardDialog");
            if(!dropConfirm||!dropConfirm->property("visible").toBool()||canvas->count()!=7){app.exit(180);return;}
            QMetaObject::invokeMethod(dropConfirm,"reject");
            if(canvas->count()!=7||!canvas->dirty()){app.exit(181);return;}
            QEventLoop closeAnimation;
            QTimer::singleShot(250,&closeAnimation,&QEventLoop::quit);
            closeAnimation.exec();
            QMetaObject::invokeMethod(window,"requestOpenBoard",Q_ARG(QVariant,QVariant(url)));
            auto discard=window->findChild<QObject*>("discardBoardChanges");
            if(!discard){app.exit(182);return;}
            QMetaObject::invokeMethod(discard,"clicked");
            if(canvas->count()!=6||canvas->dirty()){app.exit(183);return;}
            window->setProperty("currentFile",QUrl());
            canvas->newBoard();
            canvas->setMarkerSlotColor(0,QColor("#6750A4"));
            canvas->selectMarkerSlot(0); drag({200,200},{350,200});
            canvas->setMarkerSlotColor(1,QColor("#E56B6F"));
            canvas->selectMarkerSlot(1); drag({200,280},{350,280});
            canvas->setMarkerSlotColor(2,QColor("#269A83"));
            canvas->selectMarkerSlot(2); drag({430,280},{570,280});
            if(canvas->count()!=3 || canvas->markerColor()!=QColor("#269A83")){app.exit(28);return;}
            canvas->setTool("eraser"); drag({275,180},{275,220});
            if(canvas->count()!=2){app.exit(29);return;}
            canvas->undo();if(canvas->count()!=3){app.exit(30);return;}
            canvas->redo();if(canvas->count()!=2){app.exit(31);return;}
            canvas->setTool("lasso");
            const QVector<QPointF> polygon={{160,250},{610,250},{610,310},{160,310},{160,250}};
            QMouseEvent lassoDown(QEvent::MouseButtonPress,polygon.first(),polygon.first(),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&lassoDown);
            for(int i=1;i<polygon.size();++i) {
                QMouseEvent move(QEvent::MouseMove,polygon[i],polygon[i],Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QCoreApplication::sendEvent(canvas,&move);
            }
            QMouseEvent lassoUp(QEvent::MouseButtonRelease,polygon.last(),polygon.last(),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&lassoUp);
            if(canvas->selectionCount()!=2 || canvas->tool()!="select"){app.exit(32);return;}
            drag({275,280},{295,330});
            if(canvas->selectionCount()!=2){app.exit(33);return;}
            canvas->removeSelection();
            if(canvas->count()!=0){app.exit(34);return;}
            canvas->undo();
            if(canvas->count()!=2){app.exit(35);return;}
            QImage bitmap(80,40,QImage::Format_ARGB32);
            bitmap.fill(QColor("#42A5F5"));
            QMimeData imageMime;
            imageMime.setImageData(bitmap);
            if(!canvas->pasteImageData(imageMime,{500,430})||canvas->count()!=3||canvas->selectedKind()!="image"){app.exit(36);return;}
            QTemporaryDir images;
            const auto png=images.filePath("clipboard.png");
            if(!images.isValid()||!bitmap.save(png)){app.exit(37);return;}
            QMimeData fileMime;fileMime.setUrls({QUrl::fromLocalFile(png)});
            if(!canvas->pasteImageData(fileMime,{650,450})||canvas->count()!=4){app.exit(38);return;}
            if(!canvas->save(url)){app.exit(39);return;}
            if(!saved.open(QIODevice::ReadOnly)){app.exit(40);return;}
            const auto document=QJsonDocument::fromJson(saved.readAll()).object();
            saved.close();
            const auto objects=document.value("objects").toArray();
            const auto movedPoint=objects.first().toObject().value("points").toArray().first().toArray();
            if(movedPoint.size()!=2 || movedPoint[0].toInt()!=220 || movedPoint[1].toInt()!=330 ||
                QColor(objects.first().toObject().value("color").toString())!=QColor("#E56B6F")) {app.exit(46);return;}
            const auto imageObject=document.value("objects").toArray().last().toObject();
            const auto encoded=QByteArray::fromBase64(imageObject.value("imagePng").toString().toLatin1());
            const auto decoded=QImage::fromData(encoded,"PNG");
            if(decoded.size()!=bitmap.size()||decoded.pixelColor(10,10)!=bitmap.pixelColor(10,10)||
                document.value("markerSlot").toInt()!=2){app.exit(41);return;}
            canvas->newBoard();if(!canvas->load(url)||canvas->count()!=4){app.exit(42);return;}
            canvas->newBoard();
            const QStringList shapeKinds={"rect","square","ellipse","parallelogram","trapezoid","rhombus"};
            const QVector<QPointF> shapeStarts={{180,160},{380,160},{560,160},{180,330},{380,330},{560,330}};
            for(int i=0;i<shapeKinds.size();++i) {
                canvas->setTool(shapeKinds[i]);
                drag(shapeStarts[i],shapeStarts[i]+QPointF(120,80));
                if(canvas->selected()) {app.exit(47);return;}
            }
            if(canvas->count()!=6){app.exit(48);return;}
            canvas->setTool("select");drag({240,200},{240,200});
            auto shapePanel=window->findChild<QObject*>("shapeStylePanel");
            auto fillButton=window->findChild<QObject*>("shapeFillButton");
            auto strokeButton=window->findChild<QObject*>("shapeStrokeButton");
            auto palette=window->findChild<QObject*>("shapePalette");
            if(!canvas->selectedShape() || canvas->shapeFill().alpha()!=0 || canvas->shapeStroke().alpha()==0 ||
               !shapePanel || !shapePanel->property("visible").toBool() || !fillButton || !strokeButton || !palette){app.exit(49);return;}
            QMetaObject::invokeMethod(fillButton,"clicked");
            if(!palette->property("visible").toBool() ||
                !QMetaObject::invokeMethod(palette,"choose",Q_ARG(QVariant,QVariant("#FFCEAA"))) ||
                canvas->shapeFill()!=QColor("#FFCEAA")) {app.exit(50);return;}
            QMetaObject::invokeMethod(strokeButton,"clicked");
            if(palette->property("paintMode").toString()!="stroke" ||
                !QMetaObject::invokeMethod(palette,"choose",Q_ARG(QVariant,QVariant("#6750A4"))) ||
                canvas->shapeStroke()!=QColor("#6750A4")) {app.exit(51);return;}
            QMetaObject::invokeMethod(palette,"close");
            canvas->setShapeStrokeWidth(5);
            canvas->setShapeFill(QColor(255,206,170,128));
            canvas->undo();drag({240,200},{240,200});
            if(canvas->shapeFill()!=QColor("#FFCEAA")||canvas->shapeStrokeWidth()!=5){app.exit(52);return;}
            canvas->redo();drag({240,200},{240,200});
            if(canvas->shapeFill().alpha()!=128){app.exit(53);return;}
            drag({430,210},{430,210});
            if(canvas->selectedKind()!="square"){app.exit(54);return;}
            drag({500,280},{545,310});
            if(!canvas->save(url)||!saved.open(QIODevice::ReadOnly)){app.exit(55);return;}
            const auto shapeData=QJsonDocument::fromJson(saved.readAll()).object();
            saved.close();
            const auto shapeObjects=shapeData.value("objects").toArray();
            if(shapeObjects.size()!=6 || shapeData.value("version").toInt()!=4){app.exit(56);return;}
            const auto square=shapeObjects[1].toObject().value("rect").toArray();
            if(square.size()!=4 || square[2].toDouble()!=square[3].toDouble() || square[2].toDouble()<150){app.exit(57);return;}
            for(int i=0;i<shapeObjects.size();++i) {
                const auto shape=shapeObjects[i].toObject();
                if(shape.value("kind").toString()!=shapeKinds[i] || QColor(shape.value("outline").toString()).alpha()==0 ||
                   (i>0 && QColor(shape.value("fill").toString()).alpha()!=0)) {app.exit(58);return;}
            }
            canvas->newBoard();if(!canvas->load(url)||canvas->count()!=6){app.exit(59);return;}
            canvas->setTool("select");drag({240,200},{240,200});
            if(canvas->shapeFill().alpha()!=128||canvas->shapeStrokeWidth()!=5||canvas->shapeStroke()!=QColor("#6750A4")){app.exit(60);return;}
            // Version 2 shapes retain their original filled appearance.
            if(!saved.open(QIODevice::WriteOnly|QIODevice::Truncate)){app.exit(61);return;}
            QJsonObject oldShape{{"kind","rect"},{"rect",QJsonArray{180,160,120,80}},{"color","#ff123456"}};
            saved.write(QJsonDocument(QJsonObject{{"format","listen"},{"version",2},{"objects",QJsonArray{oldShape}}}).toJson());
            saved.close();
            if(!canvas->load(url)||canvas->count()!=1){app.exit(62);return;}
            canvas->setTool("select");drag({240,200},{240,200});
            if(canvas->shapeFill()!=QColor("#123456")||canvas->shapeStroke().alpha()!=0){app.exit(63);return;}
            canvas->newBoard();
            canvas->setTool("rect");drag({200,150},{360,270});drag({560,150},{720,270});drag({560,420},{720,540});
            canvas->setTool("select");drag({280,210},{280,210});
            auto lockButton=window->findChild<QObject*>("lockButton");
            auto unlockMenu=window->findChild<QObject*>("unlockMenu");
            auto unlockItem=window->findChild<QObject*>("unlockMenuItem");
            if(!lockButton||!unlockMenu||!unlockItem||!canvas->selectedShape()){app.exit(69);return;}
            QMetaObject::invokeMethod(lockButton,"clicked");
            drag({280,210},{300,230});
            if(canvas->hasSelection()){app.exit(70);return;}
            canvas->setTool("lasso");
            QVector<QPointF> lockLasso={{175,125},{745,125},{745,295},{175,295},{175,125}};
            QMouseEvent lockLassoDown(QEvent::MouseButtonPress,lockLasso.first(),lockLasso.first(),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&lockLassoDown);
            for(int i=1;i<lockLasso.size();++i) {
                QMouseEvent move(QEvent::MouseMove,lockLasso[i],lockLasso[i],Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QCoreApplication::sendEvent(canvas,&move);
            }
            QMouseEvent lockLassoUp(QEvent::MouseButtonRelease,lockLasso.last(),lockLasso.last(),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&lockLassoUp);
            if(canvas->selectionCount()!=1||canvas->selectionScreenRect().x()!=560){app.exit(71);return;}
            QPointF lockCenter(280,210);
            QMouseEvent rightDown(QEvent::MouseButtonPress,lockCenter,lockCenter,Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&rightDown);
            if(!unlockMenu->property("visible").toBool()){app.exit(72);return;}
            QMetaObject::invokeMethod(unlockItem,"triggered");
            QMetaObject::invokeMethod(unlockMenu,"close");
            if(!canvas->selectedShape()||canvas->selectionScreenRect().x()!=200){app.exit(73);return;}
            canvas->lockSelection();
            canvas->setTool("arrow");drag({356,214},{566,208});
            if(canvas->count()!=4){app.exit(74);return;}
            canvas->setTool("select");drag({640,210},{670,240});
            drag({475,225},{475,225});
            if(!canvas->selectedConnector()){app.exit(75);return;}
            drag({590,240},{641,419});
            if(!canvas->save(url)||!saved.open(QIODevice::ReadOnly)){app.exit(76);return;}
            auto linkedObjects=QJsonDocument::fromJson(saved.readAll()).object().value("objects").toArray();
            saved.close();
            auto linkedArrow=linkedObjects[3].toObject();
            if(!linkedObjects[0].toObject().value("locked").toBool() ||
                linkedArrow.value("from")!=linkedObjects[0].toObject().value("id") ||
                linkedArrow.value("to")!=linkedObjects[2].toObject().value("id") ||
                linkedArrow.value("fromAnchor").toInt()!=3 || linkedArrow.value("toAnchor").toInt()!=1){app.exit(77);return;}
            drag({640,420},{840,360});
            if(!canvas->save(url)||!saved.open(QIODevice::ReadOnly)){app.exit(78);return;}
            linkedObjects=QJsonDocument::fromJson(saved.readAll()).object().value("objects").toArray();
            saved.close();
            auto detached=linkedObjects[3].toObject();
            if(!QUuid(detached.value("to").toString()).isNull()||detached.value("toAnchor").toInt()!=-1){app.exit(79);return;}
            canvas->undo(); // restore previous attachment
            auto connectorButton=window->findChild<QObject*>("connectorButton");
            auto connectorMenu=window->findChild<QObject*>("connectorMenu");
            auto lineItem=window->findChild<QObject*>("lineMenuItem");
            if(!connectorButton||!connectorMenu||!lineItem){app.exit(80);return;}
            QMetaObject::invokeMethod(connectorButton,"clicked");
            if(!connectorMenu->property("visible").toBool()){app.exit(81);return;}
            QMetaObject::invokeMethod(lineItem,"triggered");
            QMetaObject::invokeMethod(connectorMenu,"close");
            drag({200,550},{400,550});
            if(canvas->count()!=5||canvas->tool()!="line"){app.exit(82);return;}
            if(!canvas->save(url)||!saved.open(QIODevice::ReadOnly)){app.exit(83);return;}
            linkedObjects=QJsonDocument::fromJson(saved.readAll()).object().value("objects").toArray();
            saved.close();
            linkedArrow=linkedObjects[3].toObject();
            if(linkedArrow.value("to")!=linkedObjects[2].toObject().value("id")||
                linkedObjects[4].toObject().value("kind").toString()!="line"){app.exit(84);return;}
            canvas->newBoard();
            if(!canvas->load(url)||canvas->count()!=5){app.exit(85);return;}
            canvas->setTool("select");drag({280,210},{280,210});
            if(canvas->hasSelection()){app.exit(86);return;}
            canvas->newBoard();
            const QPointF wheelCursor(400,300);
            QWheelEvent welcomeScroll(wheelCursor,wheelCursor,QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(canvas,&welcomeScroll);
            if(canvas->showWelcome() || canvas->zoom()!=1.0){app.exit(93);return;}
            canvas->newBoard();
            canvas->setTool("rect");drag({200,160},{380,260});
            canvas->setTool("select");drag({290,210},{290,210});
            const QRectF beforeWheel=canvas->selectionScreenRect();
            const double beforeZoom=canvas->zoom();
            QWheelEvent wheel(wheelCursor,wheelCursor,QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(canvas,&wheel);
            QRectF afterWheel=canvas->selectionScreenRect();
            if(canvas->zoom()!=beforeZoom || afterWheel.x()!=beforeWheel.x() || afterWheel.y()!=beforeWheel.y()-80){app.exit(94);return;}
            QWheelEvent pixelScroll(wheelCursor,wheelCursor,QPoint(0,25),QPoint(),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
            QCoreApplication::sendEvent(canvas,&pixelScroll);
            const QRectF beforeCtrl=canvas->selectionScreenRect();
            if(beforeCtrl.y()!=afterWheel.y()+25 || canvas->zoom()!=beforeZoom){app.exit(95);return;}
            QWheelEvent ctrlWheel(wheelCursor,wheelCursor,QPoint(),QPoint(0,120),Qt::NoButton,Qt::ControlModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(canvas,&ctrlWheel);
            double ratio=canvas->zoom()/beforeZoom;
            const QPointF expected=wheelCursor+(beforeCtrl.topLeft()-wheelCursor)*ratio;
            if(ratio<=1 || QLineF(expected,canvas->selectionScreenRect().topLeft()).length()>0.001){app.exit(96);return;}
            canvas->newBoard();
            canvas->setTool("pen");
            auto paletteButton=window->findChild<QObject*>("inspectorPaletteButton");
            auto inspectorPicker=window->findChild<QObject*>("inspectorColorPopup");
            auto inspectorPreview=window->findChild<QObject*>("inspectorColorPreview");
            auto inspectorApply=window->findChild<QObject*>("inspectorColorApply");
            if(!paletteButton||!inspectorPicker||!inspectorPreview||!inspectorApply){app.exit(98);return;}
            if(paletteButton->property("width").toDouble()>56||paletteButton->property("height").toDouble()>56||
                inspectorPreview->property("width").toDouble()>16){app.exit(120);return;}
            const auto markerSlots=canvas->markerColors();
            const int markerSlot=canvas->activeMarkerSlot();
            const QColor currentMarker=canvas->markerColor();
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!inspectorPicker->property("requestedOpen").toBool()){app.exit(99);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(inspectorPicker->property("requestedOpen").toBool()){app.exit(112);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!inspectorPicker->property("requestedOpen").toBool()){app.exit(113);return;}
            QMetaObject::invokeMethod(inspectorPicker,"chooseSV",Q_ARG(QVariant,QVariant(0.5)),Q_ARG(QVariant,QVariant(0.25)));
            if(inspectorPicker->property("saturation").toDouble()!=0.5||inspectorPicker->property("brightness").toDouble()!=0.75){app.exit(100);return;}
            auto applyCustom=[&](const QString &hex) {
                if(!QMetaObject::invokeMethod(inspectorPicker,"setHex",Q_ARG(QVariant,QVariant(hex)),Q_ARG(QVariant,QVariant(true)))) return false;
                QMetaObject::invokeMethod(inspectorApply,"clicked");
                return canvas->objectInk()==QColor(hex);
            };
            if(!applyCustom("#9E3E52")||canvas->markerColors()!=markerSlots||canvas->activeMarkerSlot()!=markerSlot||
                inspectorPreview->property("currentColor").value<QColor>()!=QColor("#9E3E52")||
                !inspectorPreview->property("customActive").toBool()){app.exit(101);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            QMetaObject::invokeMethod(inspectorPicker,"applyPreset",Q_ARG(QVariant,QVariant("#F8DD82")));
            if(canvas->objectInk()!=QColor("#F8DD82")||canvas->markerColors()!=markerSlots||canvas->activeMarkerSlot()!=markerSlot||
                inspectorPreview->property("customActive").toBool()){app.exit(104);return;}
            drag({200,180},{370,180});
            canvas->setTool("select");drag({285,180},{285,180});
            if(canvas->selectedKind()!="pen"||canvas->selectedColor()!=currentMarker){app.exit(102);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!applyCustom("#27A0A8")||canvas->selectedColor()!=QColor("#27A0A8")||canvas->markerColors()!=markerSlots){app.exit(103);return;}
            canvas->setTool("line");
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!applyCustom("#9E3E52")){app.exit(105);return;}
            drag({200,360},{470,360});
            canvas->setTool("select");drag({335,360},{335,360});
            if(!canvas->selectedConnector()||canvas->selectedColor()!=QColor("#9E3E52")){app.exit(106);return;}
            canvas->setTool("rect");
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!applyCustom("#27A0A8")){app.exit(107);return;}
            drag({560,180},{680,280});
            canvas->setTool("select");drag({620,230},{620,230});
            if(!canvas->selectedShape()||canvas->shapeStroke()!=QColor("#27A0A8")){app.exit(108);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!paletteButton->property("visible").toBool()||!applyCustom("#274A8A")||canvas->shapeStroke()!=QColor("#274A8A")){app.exit(121);return;}
            canvas->setTool("text");drag({500,440},{700,490});
            if(!editor->property("visible").toBool()){app.exit(109);return;}
            QMetaObject::invokeMethod(paletteButton,"clicked");
            if(!editor->property("visible").toBool()||!inspectorPicker->property("preservingEditor").toBool()||
                !applyCustom("#AB3456")||canvas->selectedColor()!=QColor("#AB3456")){app.exit(110);return;}
            field->setProperty("text","Текст своего цвета");
            canvas->setTool("select");
            if(canvas->selectedText()!="Текст своего цвета"||canvas->selectedColor()!=QColor("#AB3456")){app.exit(111);return;}
            if(canvas->markerColors()!=markerSlots||canvas->activeMarkerSlot()!=markerSlot){app.exit(115);return;}
            // Проверяем реальные клики по кнопке, включая закрытие через overlay.
            canvas->setTool("pen");
            auto paletteItem=qobject_cast<QQuickItem*>(paletteButton);
            if(!paletteItem){app.exit(116);return;}
            auto settleUi=[&] {
                QEventLoop loop;
                QTimer::singleShot(250,&loop,&QEventLoop::quit);
                loop.exec();
            };
            int mouseTime=1000;
            auto clickPalette=[&] {
                const QPointF pos=paletteItem->mapToScene(QPointF(paletteItem->width()/2,paletteItem->height()/2));
                const QPointF global=window->mapToGlobal(pos.toPoint());
                mouseTime+=500;
                qt_handleMouseEvent(window,pos,global,Qt::LeftButton,Qt::LeftButton,QEvent::MouseButtonPress,Qt::NoModifier,mouseTime);
                qt_handleMouseEvent(window,pos,global,Qt::NoButton,Qt::LeftButton,QEvent::MouseButtonRelease,Qt::NoModifier,mouseTime+1);
                settleUi();
            };
            settleUi();
            clickPalette();
            if(!inspectorPicker->property("requestedOpen").toBool()){app.exit(117);return;}
            clickPalette();
            if(inspectorPicker->property("requestedOpen").toBool()){app.exit(118);return;}
            const int previousHeight=window->height();
            window->resize(window->width(),540);
            settleUi();
            clickPalette();
            if(!inspectorPicker->property("requestedOpen").toBool()||inspectorPicker->property("height").toDouble()>canvas->height()-8){app.exit(119);return;}
            clickPalette();
            window->resize(window->width(),previousHeight);
            settleUi();

            QTemporaryDir pdfFiles;
            const QString sourcePdf=pdfFiles.filePath("source.pdf");
            const QString savedBoard=pdfFiles.filePath("annotated.listen");
            const QString exportedPdf=pdfFiles.filePath("annotated.pdf");
            {
                QPdfWriter pdf(sourcePdf);pdf.setResolution(96);
                pdf.setPageLayout(QPageLayout(QPageSize(QSizeF(300,420),QPageSize::Point),QPageLayout::Portrait,QMarginsF()));
                QPainter painter(&pdf);
                painter.setPen(Qt::black);painter.drawText(30,40,"PDF test page 1");
                pdf.setPageLayout(QPageLayout(QPageSize(QSizeF(420,300),QPageSize::Point),QPageLayout::Portrait,QMarginsF()));
                if(!pdf.newPage()){app.exit(125);return;}
                painter.drawText(30,40,"PDF test page 2");
            }
            canvas->newBoard();
            canvas->setTool("rect");drag({100,260},{200,340});
            QEventLoop pdfLoop;
            QTimer::singleShot(15000,&pdfLoop,&QEventLoop::quit);
            auto connection=QObject::connect(canvas,&Canvas::changed,&pdfLoop,[&]{if(!canvas->pdfImporting()) pdfLoop.quit();});
            canvas->importPdf(QUrl::fromLocalFile(sourcePdf));
            if(canvas->pdfImporting()) pdfLoop.exec();
            QObject::disconnect(connection);
            if(canvas->pdfImporting()||!canvas->hasPdf()||canvas->count()!=3||canvas->tool()!="pen"){app.exit(126);return;}
            if(canvas->pdfPageCount()!=2||canvas->pdfCurrentPage()!=1){app.exit(148);return;}
            if(window->title()!=QStringLiteral("Whiteboard — source.pdf")){app.exit(174);return;}
            auto nextPageButton=window->findChild<QObject*>("pdfNextPage");
            auto previousPageButton=window->findChild<QObject*>("pdfPreviousPage");
            if(!nextPageButton||!previousPageButton){app.exit(149);return;}
            QMetaObject::invokeMethod(nextPageButton,"clicked");
            if(canvas->pdfCurrentPage()!=2||canvas->pdfScrollPosition()<=0){app.exit(150);return;}
            QMetaObject::invokeMethod(previousPageButton,"clicked");
            if(canvas->pdfCurrentPage()!=1||canvas->pdfScrollPosition()!=0){app.exit(151);return;}
            canvas->setPdfScrollPosition(1-canvas->pdfScrollSize());
            if(canvas->pdfCurrentPage()!=2){app.exit(152);return;}
            QKeyEvent pageUp(QEvent::KeyPress,Qt::Key_PageUp,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&pageUp);
            if(canvas->pdfCurrentPage()!=1){app.exit(153);return;}
            settleUi();
            auto scrollBar=window->findChild<QQuickItem*>("pdfScrollBar");
            if(!scrollBar||!scrollBar->isVisible()){app.exit(154);return;}
            const QPointF scrollStart=scrollBar->mapToScene(QPointF(scrollBar->width()/2,scrollBar->height()*0.22));
            const QPointF scrollEnd=scrollBar->mapToScene(QPointF(scrollBar->width()/2,scrollBar->height()*0.94));
            mouseTime+=500;
            qt_handleMouseEvent(window,scrollStart,window->mapToGlobal(scrollStart.toPoint()),Qt::LeftButton,Qt::LeftButton,QEvent::MouseButtonPress,Qt::NoModifier,mouseTime);
            qt_handleMouseEvent(window,scrollEnd,window->mapToGlobal(scrollEnd.toPoint()),Qt::LeftButton,Qt::NoButton,QEvent::MouseMove,Qt::NoModifier,mouseTime+20);
            qt_handleMouseEvent(window,scrollEnd,window->mapToGlobal(scrollEnd.toPoint()),Qt::NoButton,Qt::LeftButton,QEvent::MouseButtonRelease,Qt::NoModifier,mouseTime+30);
            settleUi();
            if(canvas->pdfCurrentPage()!=2||canvas->pdfScrollPosition()<=0){app.exit(155);return;}
            canvas->goToPdfPage(1);
            const double split=canvas->splitPosition(),leftCenter=(split+72)/2;
            canvas->setTool("select");drag({leftCenter,120},{leftCenter,120});
            if(canvas->hasSelection()){app.exit(127);return;}
            canvas->setTool("pen");canvas->setMarkerSlotColor(0,QColor("#FF0000"));
            drag({leftCenter-40,140},{leftCenter+40,140});
            canvas->setMarkerSlotColor(1,QColor("#0060FF"));
            drag({split+80,140},{split+180,140});
            canvas->setTool("select");drag({split+150,300},{split+150,300});
            if(!canvas->selectedShape()){app.exit(133);return;}
            drag({split+150,300},{leftCenter,320});
            if(!canvas->selectedShape()||QLineF(canvas->selectionScreenRect().center(),QPointF(leftCenter,320)).length()>45){app.exit(134);return;}
            const QPointF moved=canvas->selectionScreenRect().center();
            drag(moved,{split+150,300});
            if(!canvas->selectedShape()||canvas->selectionScreenRect().center().x()<split){app.exit(135);return;}
            const QRectF rightSelection=canvas->selectionScreenRect();
            QWheelEvent pdfWheel(QPointF(leftCenter,300),QPointF(leftCenter,300),QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(canvas,&pdfWheel);
            if(canvas->selectionScreenRect()!=rightSelection){app.exit(136);return;}
            canvas->setSplitPosition(split+60);
            const double savedSplit=canvas->splitPosition();
            if(savedSplit<=split||canvas->selectionScreenRect().center().x()<=rightSelection.center().x()){app.exit(137);return;}
            if(canvas->count()!=5||!canvas->save(QUrl::fromLocalFile(savedBoard))){app.exit(128);return;}
            QFile boardFile(savedBoard);
            if(!boardFile.open(QIODevice::ReadOnly)){app.exit(138);return;}
            const auto view=QJsonDocument::fromJson(boardFile.readAll()).object().value("pdfView").toObject();
            if(view.value("source").toString().isEmpty()){app.exit(139);return;}
            boardFile.close();
            canvas->newBoard();
            if(!canvas->load(QUrl::fromLocalFile(savedBoard))||!canvas->hasPdf()||canvas->count()!=5||std::abs(canvas->splitPosition()-savedSplit)>0.01){app.exit(129);return;}
            const QByteArray original=QByteArray::fromBase64(view.value("source").toString().toLatin1());
            auto sharp=std::async(std::launch::async,[&]{return renderPdfPage(original,0,2048);}).get();
            if(sharp.isNull()||std::max(sharp.width(),sharp.height())<2000){app.exit(140);return;}
            if(!canvas->exportPdf(QUrl::fromLocalFile(exportedPdf))){app.exit(130);return;}
            auto rendered=std::async(std::launch::async,[&]{return readPdf(exportedPdf);}).get();
            if(rendered.pages.size()!=2||rendered.pages[1].size.width()<=rendered.pages[1].size.height()){app.exit(131);return;}
            int redPixels=0,bluePixels=0;
            const auto &image=rendered.pages.first().bitmap;
            for(int y=0;y<image.height();++y) for(int x=0;x<image.width();++x) {
                const QColor c=image.pixelColor(x,y);
                if(c.red()>220&&c.green()<60&&c.blue()<60) ++redPixels;
                if(c.blue()>220&&c.red()<60&&c.green()<130) ++bluePixels;
            }
            if(redPixels<20||bluePixels>20){app.exit(132);return;}
            settleUi();
            auto dividerItem=window->findChild<QQuickItem*>("pdfDivider");
            if(!dividerItem||!dividerItem->isVisible()){app.exit(141);return;}
            const QPointF dividerStart=dividerItem->mapToScene(QPointF(dividerItem->width()/2,dividerItem->height()/2));
            const QPointF dividerEnd=dividerStart-QPointF(35,0);
            const double beforeDivider=canvas->splitPosition();
            mouseTime+=500;
            qt_handleMouseEvent(window,dividerStart,window->mapToGlobal(dividerStart.toPoint()),Qt::LeftButton,Qt::LeftButton,QEvent::MouseButtonPress,Qt::NoModifier,mouseTime);
            qt_handleMouseEvent(window,dividerEnd,window->mapToGlobal(dividerEnd.toPoint()),Qt::LeftButton,Qt::NoButton,QEvent::MouseMove,Qt::NoModifier,mouseTime+20);
            qt_handleMouseEvent(window,dividerEnd,window->mapToGlobal(dividerEnd.toPoint()),Qt::NoButton,Qt::LeftButton,QEvent::MouseButtonRelease,Qt::NoModifier,mouseTime+30);
            settleUi();
            if(canvas->splitPosition()>=beforeDivider-15){app.exit(142);return;}
            canvas->closePdf();
            if(canvas->hasPdf()||canvas->count()!=3||dividerItem->isVisible()){app.exit(143);return;}
            if(!canvas->load(QUrl::fromLocalFile(savedBoard))||!canvas->hasPdf()||canvas->count()!=5){app.exit(144);return;}
            canvas->newBoard();canvas->setTool("pen");canvas->setPenWidth(12);
            const QColor leftInk=canvas->markerColor();
            canvas->setRightPenColor(QColor("#00A0FF"));
            drag({200,160},{290,160});
            QMouseEvent penRightDown(QEvent::MouseButtonPress,QPointF(200,220),QPointF(200,220),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            QMouseEvent penRightUp(QEvent::MouseButtonRelease,QPointF(290,220),QPointF(290,220),Qt::RightButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(canvas,&penRightDown);QCoreApplication::sendEvent(canvas,&penRightUp);
            const auto penPath=pdfFiles.filePath("dual-pen.listen");
            if(canvas->count()!=2||!canvas->save(QUrl::fromLocalFile(penPath))){app.exit(159);return;}
            QFile penFile(penPath);if(!penFile.open(QIODevice::ReadOnly)){app.exit(160);return;}
            const auto strokes=QJsonDocument::fromJson(penFile.readAll()).object().value("objects").toArray();
            if(strokes.size()!=2||QColor(strokes[0].toObject()["color"].toString())!=leftInk||
                QColor(strokes[1].toObject()["color"].toString())!=QColor("#00A0FF")||
                strokes[1].toObject()["strokeWidth"].toDouble()!=12){app.exit(161);return;}
            penFile.close();
            if(canvas->dirty()){app.exit(162);return;}
            canvas->undo();
            if(!canvas->dirty()){app.exit(163);return;}
            canvas->redo();
            if(canvas->dirty()){app.exit(164);return;}
            canvas->setPenWidth(5);
            auto closeDialog=window->findChild<QObject*>("closeBoardDialog");
            if(!canvas->dirty() || !closeDialog || window->close() || !closeDialog->property("visible").toBool()){app.exit(165);return;}
            QMetaObject::invokeMethod(closeDialog,"reject");
            if(!canvas->load(QUrl::fromLocalFile(penPath))||canvas->dirty()||
                canvas->penWidth()!=12||canvas->rightPenColor()!=QColor("#00A0FF")){app.exit(166);return;}
            QFile::remove(path);
            canvas->setTool("select");
            QTimer::singleShot(350, &app, [&,window] {
                QImage snapshot = window->grabWindow();
                if (!snapshot.isNull()) snapshot.save(QDir::current().filePath("whiteboard-selftest.png"));
                app.exit(0);
            });
        });
    }
    const auto args=app.arguments();
    int captureIndex=args.indexOf("--capture-ui");
    if (captureIndex>=0 && captureIndex+1<args.size()) {
        const QString path=args[captureIndex+1];
        const int pdfCaptureIndex=args.indexOf("--capture-pdf-file");
        if(pdfCaptureIndex>=0 && pdfCaptureIndex+1<args.size()) {
            const QString pdfPath=args[pdfCaptureIndex+1];
            const int pageArg=args.indexOf("--capture-pdf-page");
            const int requestedPage=pageArg>=0&&pageArg+1<args.size()?args[pageArg+1].toInt():1;
            QTimer::singleShot(500,&app,[&engine,path,pdfPath,requestedPage] {
                auto window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
                auto canvas=window?window->findChild<Canvas*>():nullptr;
                if(!canvas) return;
                QObject::connect(canvas,&Canvas::pdfOpened,window,[window,path,canvas,requestedPage]{
                    canvas->goToPdfPage(requestedPage);
                    qInfo()<<"PDF view page"<<canvas->pdfCurrentPage()<<"of"<<canvas->pdfPageCount();
                    QTimer::singleShot(800,window,[window,path]{window->grabWindow().save(path);});
                });
                canvas->importPdf(QUrl::fromLocalFile(pdfPath));
            });
        }
        if(args.contains("--capture-new-board")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto dialog=engine.rootObjects().first()->findChild<QObject*>("newBoardDialog")) QMetaObject::invokeMethod(dialog,"open");
            });
        }
        if(args.contains("--capture-marker")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto button=engine.rootObjects().first()->findChild<QObject*>("markerButton"))
                    QMetaObject::invokeMethod(button,"clicked");
            });
        }
        if(args.contains("--capture-shapes")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto button=engine.rootObjects().first()->findChild<QObject*>("shapesButton"))
                    QMetaObject::invokeMethod(button,"clicked");
            });
        }
        if(args.contains("--capture-file")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto button=engine.rootObjects().first()->findChild<QObject*>("fileButton"))
                    QMetaObject::invokeMethod(button,"clicked");
            });
        }
        if(args.contains("--capture-inspector-color")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto button=engine.rootObjects().first()->findChild<QObject*>("inspectorPaletteButton"))
                    QMetaObject::invokeMethod(button,"clicked");
            });
        }
        if(args.contains("--capture-theme-color")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto menu=engine.rootObjects().first()->findChild<QObject*>("themeMenu")) QMetaObject::invokeMethod(menu,"openCustomColor");
            });
        }
        if(args.contains("--capture-theme")) {
            QTimer::singleShot(500,&app,[&engine] {
                if(auto button=engine.rootObjects().first()->findChild<QObject*>("themeButton"))
                    QMetaObject::invokeMethod(button,"clicked");
            });
        }
        const bool stylePreview=args.contains("--capture-style");
        if(stylePreview) {
            QTimer::singleShot(500,&app,[&engine] {
                auto window=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
                auto canvas=window?window->findChild<Canvas*>():nullptr;
                if(!canvas||canvas->count()!=0) return;
                auto drag=[canvas](QPointF from,QPointF to) {
                    QMouseEvent down(QEvent::MouseButtonPress,from,from,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent move(QEvent::MouseMove,to,to,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent up(QEvent::MouseButtonRelease,to,to,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QCoreApplication::sendEvent(canvas,&down);
                    QCoreApplication::sendEvent(canvas,&move);
                    QCoreApplication::sendEvent(canvas,&up);
                };
                canvas->setTool("parallelogram");drag({460,270},{740,450});
                canvas->setTool("select");drag({600,360},{600,360});
                if(auto button=window->findChild<QObject*>("shapeFillButton")) QMetaObject::invokeMethod(button,"clicked");
            });
        }
        if(pdfCaptureIndex<0) QTimer::singleShot(1000,&app,[&engine,path,stylePreview] {
            if (auto window=qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
                auto image=window->grabWindow();
                if (!image.isNull()) image.save(path);
                if(stylePreview) {
                    auto canvas=window->findChild<Canvas*>();
                    if(canvas && canvas->count()==1 && canvas->selectedKind()=="parallelogram" &&
                       canvas->selectionScreenRect()==QRectF(460,270,280,180) && canvas->shapeFill().alpha()==0 &&
                       canvas->shapeStrokeWidth()==2 && canvas->shapeStroke()==QColor(canvas->dark()?"#E6E0E9":"#1D1B20") &&
                       canvas->tool()=="select" && window->property("currentFile").toUrl().isEmpty()) {
                        if(auto palette=window->findChild<QObject*>("shapePalette")) QMetaObject::invokeMethod(palette,"close");
                        canvas->newBoard();
                    }
                }
            }
        });
    }
    return app.exec();
}

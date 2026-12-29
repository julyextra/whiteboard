import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Controls.Material.impl
import QtQuick.Controls.impl
import QtQuick.Layouts
import QtQuick.Dialogs
import Whiteboard 1.0

ApplicationWindow {
    id: app
    objectName: "whiteboardWindow"
    width: 1280
    height: 800
    minimumWidth: 850
    minimumHeight: 540
    visible: true
    title: documentTitle ? "Whiteboard — " + documentTitle : "Whiteboard"
    property string themeMode: "system"
    property color themeSeed: "#6750A4"
    readonly property var themePresets: [
        {hex:"#6750A4",name:"Фиолетовый"}, {hex:"#4387E3",name:"Синий"},
        {hex:"#20A5B0",name:"Бирюзовый"}, {hex:"#43A35B",name:"Зелёный"},
        {hex:"#F7C948",name:"Жёлтый"}, {hex:"#F88B32",name:"Оранжевый"},
        {hex:"#EC5B55",name:"Красный"}
    ]
    readonly property bool night: themeMode === "dark" || (themeMode === "system" && Qt.styleHints.colorScheme === Qt.ColorScheme.Dark)
    property url currentFile: ""
    property string openedPdfTitle: ""
    readonly property string documentTitle: canvas.hasPdf && openedPdfTitle ? openedPdfTitle : canvas.displayFileName(currentFile)
    property bool closeApproved: false
    property bool closeAfterSave: false
    property url pendingBoard: ""
    property url boardAfterSave: ""
    onClosing: (event) => {
        if(closeApproved) return
        editor.commit()
        if(canvas.dirty) { event.accepted=false; pendingBoard=""; closeDialog.open() }
    }
    function exitWindow() {
        closeApproved=true
        Qt.callLater(() => app.close())
    }
    Material.theme: night ? Material.Dark : Material.Light
    Material.primary: theme.primary
    Material.accent: theme.primary
    Material.foreground: theme.contentOnSurface
    Material.background: theme.surface
    font.family: roboto.status === FontLoader.Ready ? roboto.name : "Segoe UI"
    font.pixelSize: 14
    color: theme.surface

    FontLoader { id: roboto; source: "qrc:/fonts/Roboto.ttf" }
    M3Theme { id: theme; objectName: "materialTheme"; dark: app.night; seed: app.themeSeed }

    function symbol(name) { return "qrc:/icons/" + name + ".svg" }
    function shapeIcon(mode) {
        switch (mode) {
        case "rect": return "rectangle"
        case "square": return "square"
        case "ellipse": return "circle"
        case "parallelogram": return "parallelogram"
        case "trapezoid": return "trapezoid"
        case "rhombus": return "rhombus"
        default: return "category"
        }
    }

    component Tool: M3IconButton {
        tokens: theme
        property string mode: ""
        selectedState: mode !== "" && canvas.tool === mode
        onClicked: if (mode !== "") canvas.tool = mode
    }
    component OutlineTool: Tool {
        id: outlineButton
        contentItem: Item {
            Symbol {
                anchors.centerIn: parent
                width: 24; height: 24
                symbolName: outlineButton.symbolName
                color: outlineButton.icon.color
            }
        }
    }
    component PenTool: OutlineTool {
        Layout.preferredHeight: 36
        padding: 6
    }
    component ActionButton: M3Button { tokens: theme }
    component ShapePaintButton: M3Button {
        id: paintButton
        tokens: theme
        property color sample: "transparent"
        property bool outlineSample: false
        foreground: theme.contentOnSurface
        leftPadding: 12
        rightPadding: 12
        contentItem: RowLayout {
            spacing: 8
            Symbol {
                symbolName: paintButton.symbolName
                color: theme.contentOnSurfaceVariant
                Layout.preferredWidth: 20; Layout.preferredHeight: 20
            }
            Label { text: paintButton.text; color: theme.contentOnSurface; font.pixelSize: 14; font.weight: Font.Medium }
            Rectangle {
                Layout.preferredWidth: 20; Layout.preferredHeight: 20
                radius: 10
                color: paintButton.outlineSample ? "transparent" : paintButton.sample
                border.width: paintButton.outlineSample && paintButton.sample.a>0 ? 3 : 1
                border.color: paintButton.outlineSample && paintButton.sample.a>0 ? paintButton.sample : theme.outline
                Symbol {
                    anchors.centerIn: parent
                    visible: paintButton.sample.a===0
                    symbolName: "block"
                    color: theme.contentOnSurfaceVariant
                    width: 18; height: 18
                }
            }
        }
    }
    component Symbol: ColorImage {
        property string symbolName: ""
        source: app.symbol(symbolName)
        fillMode: Image.PreserveAspectFit
        width: 24
        height: 24
    }
    component ThemeModeButton: M3Button {
        id: modeButton
        tokens: theme
        property string choice
        readonly property bool chosen: app.themeMode === choice
        appearance: chosen ? "tonal" : "text"
        foreground: chosen ? theme.contentOnSecondaryContainer : theme.contentOnSurface
        leftPadding: 12
        rightPadding: 12
        contentItem: RowLayout {
            spacing: 12
            Symbol { symbolName: modeButton.symbolName; color: modeButton.foreground; Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
            Label { text: modeButton.text; color: modeButton.foreground; font.pixelSize: 16; Layout.fillWidth: true }
            Symbol { visible: modeButton.chosen; symbolName: "check"; color: modeButton.foreground; Layout.preferredWidth: 22; Layout.preferredHeight: 22 }
        }
        onClicked: app.themeMode=choice
    }
    component SymbolMenu: Menu {
        id: menuControl
        width: 228
        padding: 8
        Material.elevation: 3
        background: Rectangle {
            radius: theme.shapeSmall
            color: theme.surfaceContainer
            layer.enabled: true
            layer.effect: RoundedElevationEffect { elevation: 3; roundedScale: theme.shapeSmall }
        }
    }
    component SymbolMenuItem: MenuItem {
        id: menuItem
        property string symbolName: ""
        property bool selectedChoice: false
        icon.source: app.symbol(symbolName)
        icon.color: theme.contentOnSurfaceVariant
        implicitHeight: 48
        padding: 12
        spacing: 12
        font.pixelSize: 14
        contentItem: RowLayout {
            spacing: 12
            Symbol {
                symbolName: menuItem.symbolName
                color: theme.contentOnSurfaceVariant
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
            }
            Label { text: menuItem.text; color: theme.contentOnSurface; Layout.fillWidth: true; font.pixelSize: 14; elide: Text.ElideRight }
            Symbol {
                visible: menuItem.selectedChoice
                symbolName: "check"
                color: theme.primary
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
            }
        }
        background: Rectangle {
            radius: theme.shapeSmall
            color: menuItem.selectedChoice ? theme.secondaryContainer : "transparent"
            Ripple {
                anchors.fill: parent
                clip: true
                clipRadius: parent.radius
                pressed: menuItem.pressed
                anchor: menuItem
                active: menuItem.down || menuItem.highlighted || menuItem.hovered
                color: theme.stateColor(theme.contentOnSurface, 0.10)
            }
        }
    }
    component MaterialDialog: Dialog {
        id: dialogControl
        modal: true
        anchors.centerIn: parent
        padding: 24
        spacing: 16
        width: 420
        background: Rectangle {
            radius: theme.shapeExtraLarge
            color: theme.surfaceContainerHigh
            layer.enabled: true
            layer.effect: RoundedElevationEffect { elevation: 3; roundedScale: theme.shapeExtraLarge }
        }
        header: Label {
            text: dialogControl.title
            leftPadding: 24
            rightPadding: 24
            topPadding: 24
            bottomPadding: 0
            color: theme.contentOnSurface
            font.pixelSize: 24
            font.weight: Font.Normal
        }
    }

    Shortcut { sequence: "Ctrl+S"; enabled: !canvas.pdfImporting; onActivated: app.saveBoard() }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: !canvas.pdfImporting; onActivated: { editor.commit(); saveDialog.open() } }
    Shortcut { sequence: "Ctrl+O"; enabled: !canvas.pdfImporting; onActivated: { editor.commit(); openDialog.open() } }
    Shortcut { sequence: "Ctrl+N"; enabled: !canvas.pdfImporting; onActivated: { editor.commit(); newDialog.open() } }
    Shortcut { sequence: "Ctrl+V"; enabled: !canvas.pdfImporting && !editor.visible && !inspectorColorPopup.visible && !shapePalette.opened && !newDialog.visible; onActivated: canvas.pasteImage() }
    Shortcut { sequence: "Ctrl+L"; enabled: !canvas.pdfImporting && !editor.visible && !inspectorColorPopup.visible; onActivated: canvas.lockSelection() }
    function openBoard(file) {
        if(!canvas.load(file)) return
        openedPdfTitle = ""
        currentFile = file
        toast.show("Доска открыта")
        canvas.forceActiveFocus()
    }
    function requestOpenBoard(file) {
        if(canvas.pdfImporting || closeDialog.visible || saveDialog.visible) return
        if(!canvas.isLocalBoardFile(file)) return
        editor.commit()
        if(canvas.dirty) {
            pendingBoard=file
            closeDialog.open()
        } else openBoard(file)
    }
    function saveBoard() {
        editor.commit()
        if (String(currentFile) === "") saveDialog.open()
        else if (canvas.save(currentFile)) toast.show("Доска сохранена")
    }

    FileDialog {
        id: openDialog
        title: "Открыть доску или PDF"
        nameFilters: ["Доски и PDF (*.listen *.pdf)", "Доски WHITEBOARD (*.listen)", "PDF (*.pdf)", "Все файлы (*)"]
        onAccepted: {
            if(String(selectedFile).toLowerCase().endsWith(".pdf")) canvas.importPdf(selectedFile)
            else app.requestOpenBoard(selectedFile)
        }
    }
    FileDialog {
        id: openPdfDialog
        title: "Открыть PDF"
        nameFilters: ["PDF (*.pdf)"]
        onAccepted: canvas.importPdf(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: "Сохранить доску"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "listen"
        nameFilters: ["Доски WHITEBOARD (*.listen)"]
        onAccepted: {
            const exit = app.closeAfterSave
            const nextBoard = app.boardAfterSave
            app.closeAfterSave=false
            app.boardAfterSave=""
            if(canvas.save(selectedFile)) {
                app.openedPdfTitle = ""
                app.currentFile = selectedFile
                if(exit) app.exitWindow()
                else if(String(nextBoard)!=="") app.openBoard(nextBoard)
                else toast.show("Доска сохранена")
            }
        }
        onRejected: { app.closeAfterSave=false; app.boardAfterSave="" }
    }
    FileDialog {
        id: exportPdfDialog
        title: "Сохранить PDF с пометками"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pdf"
        nameFilters: ["PDF (*.pdf)"]
        onAccepted: if(canvas.exportPdf(selectedFile)) toast.show("PDF с пометками сохранён")
    }
    MaterialDialog {
        id: pdfLoadingDialog
        title: "Открытие PDF"
        modal: true
        closePolicy: Popup.NoAutoClose
        visible: canvas.pdfImporting
        contentItem: RowLayout {
            spacing: 16
            BusyIndicator { running: canvas.pdfImporting }
            Label { text: "Загрузка страниц…"; color: theme.contentOnSurface; Layout.fillWidth:true }
        }
    }
    MaterialDialog {
        id: newDialog
        objectName: "newBoardDialog"
        title: "Новая доска?"
        contentItem: Label {
            text: "Несохранённые изменения могут быть потеряны."
            color: theme.contentOnSurfaceVariant
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }
        footer: Item {
            objectName: "newBoardFooter"
            implicitHeight: newBoardActions.implicitHeight+32
            RowLayout {
                id: newBoardActions
                objectName: "newBoardActions"
                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.top: parent.top
                anchors.topMargin: 8
                spacing: 8
                ActionButton { objectName: "newBoardCancel"; text: "Отмена"; onClicked: newDialog.reject() }
                ActionButton { objectName: "newBoardCreate"; text: "Создать"; appearance: "filled"; onClicked: newDialog.accept() }
            }
        }
        onAccepted: { canvas.newBoard(); app.currentFile = ""; app.openedPdfTitle = "" }
    }
    MaterialDialog {
        id: closeDialog
        objectName: "closeBoardDialog"
        onRejected: app.pendingBoard=""
        title: "Сохранить изменения?"
        width: 460
        contentItem: Label {
            text: String(app.pendingBoard)==="" ? "На доске есть несохранённые изменения." : "Сохранить текущую доску перед открытием другого файла?"
            color: theme.contentOnSurfaceVariant
            wrapMode: Text.WordWrap
        }
        footer: Item {
            implicitHeight: closeActions.implicitHeight+32
            RowLayout {
                id: closeActions
                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.top: parent.top
                anchors.topMargin: 8
                spacing: 8
                ActionButton { text: "Отмена"; onClicked: closeDialog.reject() }
                ActionButton {
                    objectName: "discardBoardChanges"
                    text: "Не сохранять"
                    onClicked: {
                        const nextBoard=app.pendingBoard
                        app.pendingBoard=""
                        closeDialog.close()
                        if(String(nextBoard)==="") app.exitWindow()
                        else app.openBoard(nextBoard)
                    }
                }
                ActionButton {
                    text: "Сохранить"
                    appearance: "filled"
                    onClicked: {
                        const nextBoard=app.pendingBoard
                        app.pendingBoard=""
                        closeDialog.close()
                        if(String(app.currentFile)==="") {
                            app.closeAfterSave=String(nextBoard)===""
                            app.boardAfterSave=nextBoard
                            saveDialog.open()
                        } else if(canvas.save(app.currentFile)) {
                            if(String(nextBoard)==="") app.exitWindow()
                            else app.openBoard(nextBoard)
                        }
                    }
                }
            }
        }
    }
    Item {
        id: top
        anchors.top: parent.top
        width: parent.width
        height: 64
        z: 5
        RowLayout {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12
            ActionButton {
                id: fileButton
                objectName: "fileButton"
                background: Rectangle {
                    radius: height/2
                    color: theme.secondaryContainer
                    layer.enabled: true
                    layer.effect: RoundedElevationEffect { elevation: 2; roundedScale: 24 }
                    Ripple {
                        anchors.fill: parent
                        clip: true
                        clipRadius: parent.radius
                        anchor: fileButton
                        pressed: fileButton.pressed
                        active: fileButton.hovered || fileButton.down || fileButton.visualFocus
                        color: theme.stateColor(fileButton.foreground,0.10)
                    }
                }
                text: "Файл"
                appearance: "tonal"
                leftPadding: 16
                rightPadding: 16
                Accessible.name: "Меню файла"
                contentItem: RowLayout {
                    spacing: 8
                    Label {
                        text: "Файл"
                        color: fileButton.foreground
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Symbol {
                        symbolName: "expand_more"
                        color: fileButton.foreground
                        Layout.preferredWidth: 20
                        Layout.preferredHeight: 20
                    }
                }
                // Все команды файла собрал здесь, горячие клавиши остались прежними.
                onClicked: {
                    if (fileMenu.opened) { fileMenu.close(); return }
                    fileMenu.popup(fileButton, fileButton.width - fileMenu.width, fileButton.height + 4)
                }
            }
            Tool {
                id: themeButton
                objectName: "themeButton"
                background: Rectangle {
                    radius: height/2
                    color: themeButton.selectedState ? theme.secondaryContainer : theme.surfaceContainerHigh
                    layer.enabled: true
                    layer.effect: RoundedElevationEffect { elevation: 2; roundedScale: 24 }
                    Ripple {
                        anchors.fill: parent
                        clip: true
                        clipRadius: parent.radius
                        anchor: themeButton
                        pressed: themeButton.pressed
                        active: themeButton.hovered || themeButton.down || themeButton.visualFocus
                        color: theme.stateColor(themeButton.foreground,0.10)
                    }
                }
                symbolName: app.night ? "dark_mode" : "light_mode"
                tip: "Цветовая тема"
                selectedState: themeMenu.opened
                onClicked: {
                    if(themeMenu.opened){themeMenu.close();return}
                    let p=themeButton.mapToItem(top,themeButton.width-themeMenu.width,themeButton.height+4)
                    themeMenu.x=Math.max(8,Math.min(p.x,top.width-themeMenu.width-8))
                    themeMenu.y=p.y
                    themeMenu.open()
                }
            }
        }
        SymbolMenu {
            id: fileMenu
            objectName: "fileMenu"
            width: canvas.hasPdf ? 300 : 228
            SymbolMenuItem {
                objectName: "fileCreateItem"
                symbolName: "note_add"
                text: "Создать"
                onTriggered: { editor.commit(); newDialog.open() }
            }
            SymbolMenuItem {
                objectName: "fileOpenItem"
                symbolName: "folder_open"
                text: "Открыть"
                onTriggered: { editor.commit(); openDialog.open() }
            }
            SymbolMenuItem {
                objectName: "fileOpenPdfItem"
                symbolName: "folder_open"
                text: "Открыть PDF"
                onTriggered: { editor.commit(); openPdfDialog.open() }
            }
            SymbolMenuItem {
                objectName: "fileClosePdfItem"
                symbolName: "close"
                text: "Закрыть PDF"
                implicitHeight: canvas.hasPdf ? 48 : 0
                height: implicitHeight
                visible: canvas.hasPdf
                enabled: canvas.hasPdf
                onTriggered: { editor.commit(); canvas.closePdf(); app.openedPdfTitle = "" }
            }
            SymbolMenuItem {
                objectName: "fileSaveItem"
                symbolName: "save"
                text: "Сохранить"
                onTriggered: app.saveBoard()
            }
            SymbolMenuItem {
                objectName: "fileExportPdfItem"
                symbolName: "save"
                text: "Сохранить PDF с пометками"
                implicitHeight: canvas.hasPdf ? 48 : 0
                height: implicitHeight
                visible: canvas.hasPdf
                enabled: canvas.hasPdf
                onTriggered: { editor.commit(); exportPdfDialog.open() }
            }
        }
        Popup {
            id: themeMenu
            objectName: "themeMenu"
            parent: top
            width: 390
            padding: 12
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            function selectPreset(index) { app.themeSeed=app.themePresets[index].hex }
            function openCustomColor() { close();inspectorColorPopup.openForTheme() }
            background: Rectangle {
                radius: theme.shapeLarge
                color: theme.surfaceContainer
                layer.enabled: true
                layer.effect: RoundedElevationEffect { elevation: 3; roundedScale: theme.shapeLarge }
            }
            enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: theme.durationShort } }
            exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: theme.durationShort } }
            contentItem: ColumnLayout {
                spacing: 4
                ThemeModeButton { symbolName:"light_mode";text:"Светлая";choice:"light";Layout.fillWidth:true }
                ThemeModeButton { symbolName:"dark_mode";text:"Тёмная";choice:"dark";Layout.fillWidth:true }
                ThemeModeButton { symbolName:"palette";text:"Как в системе";choice:"system";Layout.fillWidth:true }
                Rectangle { Layout.fillWidth:true;Layout.preferredHeight:1;Layout.topMargin:4;Layout.bottomMargin:4;color:theme.outlineVariant }
                Label {text:"Цвет темы";font.pixelSize:14;font.weight:Font.Medium;color:theme.contentOnSurfaceVariant;Layout.leftMargin:8;Layout.topMargin:4;Layout.bottomMargin:4}
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 3
                    Repeater {
                        model: app.themePresets
                        delegate: Button {
                            id: themeSwatch
                            required property int index
                            required property var modelData
                            objectName: "themePreset"+index
                            readonly property color sample: modelData.hex
                            readonly property bool chosen: String(app.themeSeed).slice(-6).toLowerCase()===modelData.hex.slice(-6).toLowerCase()
                            Layout.preferredWidth: 42;Layout.preferredHeight: 42
                            leftInset:0;rightInset:0;topInset:0;bottomInset:0
                            padding:9
                            display:AbstractButton.IconOnly
                            icon.source:chosen?app.symbol("check"):""
                            icon.width:20;icon.height:20
                            icon.color:0.2126*sample.r+0.7152*sample.g+0.0722*sample.b>0.55?"#1D1B20":"#FFFFFF"
                            contentItem: Item {
                                implicitWidth:24;implicitHeight:24
                                Symbol {
                                    visible:themeSwatch.chosen
                                    anchors.centerIn:parent
                                    symbolName:"check";color:themeSwatch.icon.color
                                    width:22;height:22
                                }
                            }
                            Accessible.name:modelData.name
                            ToolTip.visible:hovered
                            ToolTip.text:modelData.name
                            ToolTip.delay:450
                            background:Rectangle {
                                radius:width/2;color:"transparent"
                                border.width:themeSwatch.chosen?2:0
                                border.color:theme.primary
                                Rectangle {
                                    anchors.fill:parent;anchors.margins:4
                                    radius:width/2;color:themeSwatch.sample
                                    Ripple {
                                        anchors.fill:parent;clip:true;clipRadius:parent.radius
                                        pressed:themeSwatch.pressed;anchor:themeSwatch
                                        active:themeSwatch.down||themeSwatch.hovered||themeSwatch.visualFocus
                                        color:theme.stateColor(themeSwatch.icon.color,0.12)
                                    }
                                }
                            }
                            onClicked:themeMenu.selectPreset(index)
                        }
                    }
                    Button {
                        id: customSeedButton
                        objectName: "customSeedButton"
                        readonly property bool chosen: !app.themePresets.some(p=>p.hex.slice(-6).toLowerCase()===String(app.themeSeed).slice(-6).toLowerCase())
                        Layout.preferredWidth:42;Layout.preferredHeight:42
                        leftInset:0;rightInset:0;topInset:0;bottomInset:0
                        padding:4
                        Accessible.name:"Свой цвет темы"
                        ToolTip.visible:hovered
                        ToolTip.text:"Свой цвет темы"
                        ToolTip.delay:450
                        contentItem: Item {
                            implicitWidth:34;implicitHeight:34
                            Rectangle {
                                visible:customSeedButton.chosen;anchors.centerIn:parent
                                width:21;height:21;radius:10.5;color:Qt.rgba(0,0,0,0.45)
                                Symbol {anchors.centerIn:parent;symbolName:"check";color:"#FFFFFF";width:18;height:18}
                            }
                        }
                        background:Rectangle {
                            radius:width/2;color:"transparent"
                            border.width:customSeedButton.chosen?2:0
                            border.color:theme.primary
                            Image {
                                anchors.centerIn:parent
                                width:34;height:34
                                source:app.symbol("rainbow-wheel")
                                sourceSize.width:34;sourceSize.height:34
                                fillMode:Image.PreserveAspectFit
                            }
                        }
                        onClicked:themeMenu.openCustomColor()
                    }
                }
            }
        }
    }

    Rectangle {
        id: boardArea
        anchors.fill: parent
        clip: true
        color: theme.surface
        BoardCanvas {
            id: canvas
            anchors.fill: parent
            dark: app.night
            gridColor: theme.outlineVariant
            selectionColor: theme.primary
            focus: true
            onEditRequested: (value, x, y, w, h) => {
                editor.x = x
                editor.y = y
                editor.width = w
                editor.baseHeight = h
                editField.text = value
                editor.visible = true
                editField.forceActiveFocus()
            }
            onFinishEditingRequested: editor.commit()
            onUnlockRequested: (id,x,y) => {
                unlockMenu.objectId=id
                unlockMenu.popup(boardArea,Math.min(x,boardArea.width-unlockMenu.width-8),Math.min(y,boardArea.height-64))
            }
            onError: (message) => toast.show(message)
            onPdfOpened: (fileName) => {
                app.openedPdfTitle = fileName
                toast.show("PDF открыт слева. Справа — доска.")
            }
        }
        DropArea {
            anchors.fill: parent
            enabled: !canvas.pdfImporting && !closeDialog.visible && !saveDialog.visible
            function boardUrl(urls) {
                for(const url of urls) if(canvas.isLocalBoardFile(url)) return url
                return ""
            }
            onEntered: (drag) => { drag.accepted=drag.hasUrls && (drag.supportedActions & Qt.CopyAction)!==0 && String(boardUrl(drag.urls))!=="" }
            onDropped: (drop) => {
                if(!drop.hasUrls || (drop.supportedActions & Qt.CopyAction)===0) return
                const file=boardUrl(drop.urls)
                if(String(file)==="") return
                drop.accept(Qt.CopyAction)
                app.requestOpenBoard(file)
            }
        }
        Item {
            id: pdfDivider
            objectName: "pdfDivider"
            visible: canvas.hasPdf
            z: 4
            x: canvas.splitPosition-width/2
            width: 14; height: parent.height
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                height: parent.height; width: 2
                color: dividerDrag.containsMouse || dividerDrag.pressed ? theme.primary : theme.outlineVariant
            }
            Rectangle {
                anchors.centerIn: parent
                width: 10; height: 44; radius: 5
                color: dividerDrag.pressed ? theme.primary : theme.surfaceContainerHigh
                border.color:theme.outlineVariant
                Rectangle { anchors.centerIn:parent; width:2;height:22;radius:1;color:dividerDrag.pressed?theme.contentOnPrimary:theme.contentOnSurfaceVariant }
            }
            MouseArea {
                id: dividerDrag
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                onPressed: editor.commit()
                onPositionChanged: (mouse)=> { if(pressed) canvas.splitPosition=mapToItem(boardArea,mouse.x,mouse.y).x }
            }
        }
        ScrollBar {
            id: pdfScrollBar
            objectName: "pdfScrollBar"
            orientation: Qt.Vertical
            visible: canvas.hasPdf && canvas.pdfScrollSize<1
            policy: ScrollBar.AlwaysOn
            z: 3
            x: canvas.splitPosition-width-8
            y: 8
            width: 12
            height: Math.max(0,boardArea.height-16)
            padding: 2
            minimumSize: 0.035
            size: canvas.pdfScrollSize
            position: canvas.pdfScrollPosition
            onPositionChanged: if(pressed) canvas.pdfScrollPosition=position
            contentItem: Rectangle {
                radius: width/2
                color: pdfScrollBar.pressed ? theme.primary : theme.outline
                opacity: pdfScrollBar.pressed || pdfScrollBar.hovered ? 1 : 0.72
            }
            background: Rectangle { radius:width/2;color:theme.stateColor(theme.contentOnSurface,0.06) }
        }
        M3Panel {
            visible: canvas.hasPdf
            tokens: theme
            z: 2
            x: Math.max(12,canvas.splitPosition-width-24)
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            padding: 4
            cornerRadius: 28
            GridLayout {
                columns: canvas.splitPosition<390 ? 1 : 2
                columnSpacing: 4;rowSpacing: 0
                RowLayout {
                    spacing:0
                    Tool {
                        objectName: "pdfPreviousPage"
                        symbolName: "chevron_left";tip:"Предыдущая страница"
                        enabled: canvas.pdfCurrentPage>1
                        onClicked:canvas.goToPdfPage(canvas.pdfCurrentPage-1)
                    }
                    Label {
                        objectName: "pdfPageIndicator"
                        text: canvas.pdfCurrentPage+" / "+canvas.pdfPageCount
                        Layout.minimumWidth: 48;horizontalAlignment:Text.AlignHCenter
                        color:theme.contentOnSurface;font.pixelSize:14
                        ToolTip.visible: pageHover.hovered
                        ToolTip.text: "Страница "+canvas.pdfCurrentPage+" из "+canvas.pdfPageCount
                        HoverHandler {id:pageHover}
                    }
                    Tool {
                        objectName: "pdfNextPage"
                        symbolName: "chevron_right";tip:"Следующая страница"
                        enabled: canvas.pdfCurrentPage<canvas.pdfPageCount
                        onClicked:canvas.goToPdfPage(canvas.pdfCurrentPage+1)
                    }
                }
                RowLayout {
                    spacing:0
                    Tool { symbolName:"remove";tip:"Уменьшить PDF";onClicked:canvas.zoomPdfBy(1/1.2) }
                    Label { text:Math.round(canvas.pdfZoom*100)+"%";Layout.minimumWidth:48;horizontalAlignment:Text.AlignHCenter;color:theme.contentOnSurface;font.pixelSize:14 }
                    Tool { symbolName:"add";tip:"Увеличить PDF";onClicked:canvas.zoomPdfBy(1.2) }
                }
            }
        }
        SymbolMenu {
            id: unlockMenu
            objectName: "unlockMenu"
            property string objectId: ""
            SymbolMenuItem {
                objectName: "unlockMenuItem"
                symbolName: "lock_open"
                text: "Разблокировать"
                onTriggered: canvas.unlockObject(unlockMenu.objectId)
            }
        }
        Column {
            anchors.centerIn: parent
            visible: canvas.showWelcome
            spacing: 8
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                objectName: "welcomeHeading"
                text: "Начните с чистого холста"
                font.pixelSize: 28
                font.weight: Font.Normal
                color: theme.contentOnSurface
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Выберите инструмент и нажмите на любое место."
                font.pixelSize: 14
                color: theme.contentOnSurfaceVariant
            }
        }
        Flickable {
            id: toolRail
            z: 2
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            height: Math.min(parent.height - 64, railSections.height + 24)
            width: 82
            contentWidth: width
            contentHeight: railSections.height + 24
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: railSections
                x: 16; y: 12
                spacing: 12
                M3Panel {
                    id: tools
                    tokens: theme
                    padding: 4
                    cornerRadius: 28
                    surfaceColor: theme.surfaceContainer
                    elevation: 3
                    ColumnLayout {
                        spacing: 0
                        OutlineTool { symbolName: "arrow_selector_tool"; mode: "select"; tip: "Выделение" }
                        OutlineTool { symbolName: "pan_tool"; mode: "hand"; tip: "Перемещение холста" }
                        Rectangle { Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 24; Layout.preferredHeight: 1; Layout.topMargin: 4; Layout.bottomMargin: 4; color: theme.outlineVariant }
                        OutlineTool { symbolName: "title"; mode: "text"; tip: "Текст" }
                        OutlineTool {
                            id: shapesButton
                            objectName: "shapesButton"
                            symbolName: app.shapeIcon(canvas.tool)
                            tip: "Фигуры"
                            selectedState: canvas.shapeTool || shapeMenu.opened
                            onClicked: shapeMenu.popup(shapesButton, shapesButton.width + 8, 0)
                            Rectangle {
                                anchors.right: parent.right; anchors.bottom: parent.bottom
                                anchors.rightMargin: 3; anchors.bottomMargin: 3
                                width: 15; height: 15; radius: 7.5
                                color: shapesButton.selectedState ? theme.secondaryContainer : theme.surfaceContainer
                                Symbol {
                                    anchors.centerIn: parent
                                    symbolName: "expand_more"
                                    color: shapesButton.foreground
                                    width: 14; height: 14
                                }
                            }
                        }
                        OutlineTool {
                            id: connectorButton
                            objectName: "connectorButton"
                            symbolName: canvas.tool==="line"?"horizontal_rule":"arrow_right_alt"
                            tip:"Линии и стрелки"
                            selectedState:canvas.connectorTool||connectorMenu.opened
                            onClicked:connectorMenu.popup(connectorButton,connectorButton.width+8,0)
                            Rectangle {
                                anchors.right:parent.right;anchors.bottom:parent.bottom
                                anchors.rightMargin:3;anchors.bottomMargin:3
                                width:15;height:15;radius:7.5
                                color:connectorButton.selectedState?theme.secondaryContainer:theme.surfaceContainer
                                Symbol {anchors.centerIn:parent;symbolName:"expand_more";color:connectorButton.foreground;width:14;height:14}
                            }
                        }
                        OutlineTool {
                            id: markerButton
                            objectName: "markerButton"
                            symbolName: canvas.tool === "eraser" ? "ink_eraser" : canvas.tool === "lasso" ? "lasso_select" : "pen_nib"
                            tip: "Рисование — перо, ластик и лассо"
                            selectedState: canvas.tool === "pen" || canvas.tool === "eraser" || canvas.tool === "lasso" || markerPopup.opened
                            onClicked: {
                                canvas.tool = "pen"
                                if (markerPopup.opened) { markerPopup.close(); return }
                                let position = markerButton.mapToItem(boardArea, markerButton.width + 12, 0)
                                markerPopup.x = position.x
                                markerPopup.y = Math.max(8, Math.min(position.y + (markerButton.height - markerPopup.implicitHeight)/2, boardArea.height - markerPopup.implicitHeight - 8))
                                markerPopup.open()
                            }
                            Rectangle {
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: 7
                                anchors.bottomMargin: 7
                                width: 12; height: 12; radius: 6
                                visible: canvas.tool === "pen"
                                color: canvas.markerColor
                                border.width: 1.5
                                border.color: markerButton.selectedState ? theme.secondaryContainer : theme.surfaceContainer
                            }
                        }
                        OutlineTool { symbolName: "image"; tip: "Вставить изображение (Ctrl+V)"; onClicked: canvas.pasteImage() }
                    }
                    SymbolMenu {
                        id: shapeMenu
                        objectName: "shapeMenu"
                        SymbolMenuItem {
                            objectName: "rectangleMenuItem"
                            symbolName: "rectangle"; text: "Прямоугольник"
                            selectedChoice: canvas.tool === "rect"
                            onTriggered: canvas.tool = "rect"
                        }
                        SymbolMenuItem {
                            objectName: "ellipseMenuItem"
                            symbolName: "circle"; text: "Эллипс"
                            selectedChoice: canvas.tool === "ellipse"
                            onTriggered: canvas.tool = "ellipse"
                        }
                        SymbolMenuItem {
                            objectName: "squareMenuItem"
                            symbolName: "square"; text: "Квадрат"
                            selectedChoice: canvas.tool === "square"
                            onTriggered: canvas.tool = "square"
                        }
                        SymbolMenuItem {
                            objectName: "parallelogramMenuItem"
                            symbolName: "parallelogram"; text: "Параллелограмм"
                            selectedChoice: canvas.tool === "parallelogram"
                            onTriggered: canvas.tool = "parallelogram"
                        }
                        SymbolMenuItem {
                            objectName: "trapezoidMenuItem"
                            symbolName: "trapezoid"; text: "Трапеция"
                            selectedChoice: canvas.tool === "trapezoid"
                            onTriggered: canvas.tool = "trapezoid"
                        }
                        SymbolMenuItem {
                            objectName: "rhombusMenuItem"
                            symbolName: "rhombus"; text: "Ромб"
                            selectedChoice: canvas.tool === "rhombus"
                            onTriggered: canvas.tool = "rhombus"
                        }
                    }
                    SymbolMenu {
                        id: connectorMenu
                        objectName: "connectorMenu"
                        SymbolMenuItem {
                            objectName:"lineMenuItem";symbolName:"horizontal_rule";text:"Линия"
                            selectedChoice:canvas.tool==="line";onTriggered:canvas.tool="line"
                        }
                        SymbolMenuItem {
                            objectName:"arrowMenuItem";symbolName:"arrow_right_alt";text:"Стрелка"
                            selectedChoice:canvas.tool==="arrow";onTriggered:canvas.tool="arrow"
                        }
                    }
                }
                M3Panel {
                    tokens: theme
                    padding: 4
                    cornerRadius: 28
                    elevation: 3
                    ColumnLayout {
                        spacing: 0
                        OutlineTool { symbolName: "undo"; tip: "Отменить (Ctrl+Z)"; enabled: canvas.canUndo; onClicked: canvas.undo() }
                        OutlineTool { symbolName: "redo"; tip: "Повторить (Ctrl+Y)"; enabled: canvas.canRedo; onClicked: canvas.redo() }
                    }
                }
            }
        }
        Popup {
            id: markerPopup
            objectName: "markerPopup"
            parent: boardArea
            width: 56
            padding: 4
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle {
                radius: 28
                color: theme.surfaceContainer
                layer.enabled: true
                layer.effect: RoundedElevationEffect { elevation: 3; roundedScale: 28 }
            }
            enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: theme.durationShort } }
            exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: theme.durationShort } }
            contentItem: ColumnLayout {
                spacing: 0
                PenTool {
                    objectName: "markerPenAction"
                    symbolName: "pen_nib"
                    tip: "Перо"
                    selectedState: canvas.tool === "pen"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: { canvas.tool = "pen"; markerPopup.close() }
                }
                PenTool {
                    objectName: "eraserAction"
                    symbolName: "ink_eraser"
                    tip: "Ластик"
                    selectedState: canvas.tool === "eraser"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: { canvas.tool = "eraser"; markerPopup.close() }
                }
                PenTool {
                    objectName: "lassoAction"
                    symbolName: "lasso_select"
                    tip: "Лассо"
                    selectedState: canvas.tool === "lasso"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: { canvas.tool = "lasso"; markerPopup.close() }
                }
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 1
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    color: theme.outlineVariant
                }
                PenTool {
                    objectName: "penWidthAction"
                    symbolName: "line_weight"
                    tip: "Толщина пера · " + canvas.penWidth + " px"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: { markerPopup.close(); penWidthPopup.open() }
                }
                Repeater {
                    model: [false, true]
                    delegate: Button {
                        id: penColorChip
                        required property bool modelData
                        readonly property color ink: modelData ? canvas.rightPenColor : canvas.markerColor
                        Layout.preferredWidth: 42
                        Layout.preferredHeight: 34
                        Layout.alignment: Qt.AlignHCenter
                        padding: 0
                        leftInset:0;rightInset:0;topInset:0;bottomInset:0
                        Accessible.name: modelData ? "Цвет пера для ПКМ" : "Цвет пера для ЛКМ"
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: Accessible.name
                        contentItem: Item {}
                        background: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 28;height: 28;radius: 14
                                color: penColorChip.ink
                                border.color: theme.outline
                                Text {
                                    id: slotLetter
                                    text: penColorChip.modelData ? "R" : "L"
                                    font.family: penColorChip.font.family
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: 0.2126*penColorChip.ink.r+0.7152*penColorChip.ink.g+0.0722*penColorChip.ink.b>0.48 ? "#1D1B20" : "#FFFFFF"
                                    // Центрируем видимую букву, учитывая поля глифа шрифта.
                                    x: (parent.width-letterMetrics.tightBoundingRect.width)/2-letterMetrics.tightBoundingRect.x
                                    y: (parent.height-letterMetrics.tightBoundingRect.height)/2-letterMetrics.tightBoundingRect.y-baselineOffset
                                    TextMetrics { id: letterMetrics; font: slotLetter.font; text: slotLetter.text }
                                }
                            }
                        }
                        onClicked: { markerPopup.close(); inspectorColorPopup.openForPen(modelData ? -2 : canvas.activeMarkerSlot) }
                    }
                }
            }
        }
        Popup {
            id: penWidthPopup
            parent: boardArea
            x: markerPopup.x + markerPopup.width + 8
            y: Math.min(markerPopup.y, boardArea.height - height - 8)
            width: 220
            padding: 16
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle { radius: theme.shapeLarge; color: theme.surfaceContainerHigh }
            contentItem: ColumnLayout {
                Label { text: "Толщина пера · " + canvas.penWidth + " px"; color: theme.contentOnSurface }
                Slider {
                    objectName: "penWidthSlider"
                    Accessible.name: "Толщина пера"
                    Layout.fillWidth: true
                    from: 1; to: 32; stepSize: 1
                    value: canvas.penWidth
                    onMoved: canvas.penWidth = value
                }
            }
        }
        M3Panel {
            id: shapeStylePanel
            objectName: "shapeStylePanel"
            tokens: theme
            z: 4
            padding: 4
            cornerRadius: 28
            elevation: 3
            surfaceColor: theme.surfaceContainer
            readonly property rect selectedRect: canvas.selectionScreenRect
            visible: canvas.selectedShape && selectedRect.x < boardArea.width &&
                selectedRect.x + selectedRect.width > 0 && selectedRect.y < boardArea.height &&
                selectedRect.y + selectedRect.height > 0
            x: Math.max(90,Math.min(boardArea.width-width-12,selectedRect.x+selectedRect.width/2-width/2))
            y: {
                let above=selectedRect.y-height-12
                let below=selectedRect.y+selectedRect.height+12
                return Math.max(8,Math.min(boardArea.height-height-8,above>=8?above:below))
            }
            RowLayout {
                spacing: 0
                ShapePaintButton {
                    id: fillButton
                    objectName: "shapeFillButton"
                    text: "Заливка"
                    symbolName: "format_color_fill"
                    sample: canvas.shapeFill
                    appearance: shapePalette.opened && shapePalette.paintMode === "fill" ? "tonal" : "text"
                    onClicked: shapePalette.openFor("fill",fillButton)
                }
                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: theme.outlineVariant }
                ShapePaintButton {
                    id: strokeButton
                    objectName: "shapeStrokeButton"
                    text: "Обводка"
                    symbolName: "border_color"
                    sample: canvas.shapeStroke
                    outlineSample: true
                    appearance: shapePalette.opened && shapePalette.paintMode === "stroke" ? "tonal" : "text"
                    onClicked: shapePalette.openFor("stroke",strokeButton)
                }
                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: theme.outlineVariant }
                Tool {objectName:"lockButton";symbolName:"lock";tip:"Закрепить (Ctrl+L)";onClicked:canvas.lockSelection()}
                Tool { symbolName: "delete"; tip: "Удалить фигуру"; foreground: theme.error; onClicked: canvas.removeSelection() }
            }
        }

        Popup {
            id: shapePalette
            objectName: "shapePalette"
            parent: boardArea
            width: 276
            padding: 16
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            property string paintMode: "fill"
            readonly property color currentColor: paintMode === "fill" ? canvas.shapeFill : canvas.shapeStroke
            readonly property var colors: ["#F8DD82","#F8B8C6","#FFCEAA","#B13E54",
                "#FF9F43","#F2B039","#269A83","#BCE5CC","#12824C",
                "#6750A4","#D0BCFF","#455FA7","#C7D5FF","#58A5EB",
                "#1D1B20","#49454F","#938F99","#CAC4D0","#FFFFFF"]
            function apply(value) {
                if (paintMode === "fill") canvas.setShapeFill(value)
                else canvas.setShapeStroke(value)
            }
            function choose(value) {
                if (value === "transparent") {
                    apply("transparent")
                    opacitySlider.value=0
                } else {
                    let parsed=String(value)
                    customHex.text="#" + parsed.slice(-6).toUpperCase()
                    if (opacitySlider.value===0) opacitySlider.value=100
                    let sample=customHex.text
                    let red=parseInt(sample.slice(1,3),16)/255
                    let green=parseInt(sample.slice(3,5),16)/255
                    let blue=parseInt(sample.slice(5,7),16)/255
                    apply(Qt.rgba(red,green,blue,opacitySlider.value/100))
                }
            }
            function applyOpacity() {
                let base=customHex.acceptableInput ? customHex.text : "#6750A4"
                let red=parseInt(base.slice(1,3),16)/255
                let green=parseInt(base.slice(3,5),16)/255
                let blue=parseInt(base.slice(5,7),16)/255
                apply(Qt.rgba(red,green,blue,opacitySlider.value/100))
            }
            function openFor(mode, anchor) {
                paintMode=mode
                customHex.text=currentColor.a>0?"#"+String(currentColor).slice(-6).toUpperCase():"#6750A4"
                opacitySlider.value=currentColor.a>0?Math.round(currentColor.a*100):100
                outlineSlider.value=canvas.shapeStrokeWidth
                let p=anchor.mapToItem(boardArea,0,anchor.height+8)
                x=Math.max(86,Math.min(p.x,boardArea.width-width-8))
                open()
                let h=implicitHeight
                y=Math.max(8,Math.min(p.y,boardArea.height-h-8))
                if (p.y+h>boardArea.height && shapeStylePanel.y-h-8>=8)
                    y=shapeStylePanel.y-h-8
            }
            background: Rectangle {
                radius: theme.shapeLarge
                color: theme.surfaceContainerHigh
                layer.enabled: true
                layer.effect: RoundedElevationEffect { elevation: 3; roundedScale: theme.shapeLarge }
            }
            enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: theme.durationShort } }
            exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: theme.durationShort } }
            Connections {
                target: canvas
                function onChanged() { if (shapePalette.opened && !canvas.selectedShape) shapePalette.close() }
            }
            contentItem: ColumnLayout {
                spacing: 10
                Label {
                    text: shapePalette.paintMode === "fill" ? "Цвет заливки" : "Цвет обводки"
                    color: theme.contentOnSurface
                    font.pixelSize: 16
                    font.weight: Font.Medium
                    Layout.fillWidth: true
                }
                GridLayout {
                    columns: 5
                    columnSpacing: 4
                    rowSpacing: 4
                    Layout.alignment: Qt.AlignHCenter
                    Repeater {
                        model: ["transparent"].concat(shapePalette.colors)
                        delegate: Button {
                            id: paintSwatch
                            required property string modelData
                            readonly property bool emptyColor: modelData === "transparent"
                            readonly property color sample: modelData
                            readonly property bool chosen: emptyColor ? shapePalette.currentColor.a === 0 :
                                shapePalette.currentColor.a > 0 && String(shapePalette.currentColor).slice(-6).toLowerCase()===modelData.slice(-6).toLowerCase()
                            Layout.preferredWidth: 42; Layout.preferredHeight: 42
                            leftInset: 0; rightInset: 0; topInset: 0; bottomInset: 0
                            padding: 10
                            display: AbstractButton.IconOnly
                            icon.source: emptyColor ? app.symbol("block") : chosen ? app.symbol("check") : ""
                            icon.width: 20; icon.height: 20
                            icon.color: emptyColor ? theme.contentOnSurfaceVariant :
                                (Math.max(sample.r,sample.g,sample.b)+Math.min(sample.r,sample.g,sample.b))/2 > 0.53 ? "#1D1B20" : "#FFFFFF"
                            Accessible.name: emptyColor ? "Без цвета" : modelData
                            ToolTip.visible: hovered
                            ToolTip.text: emptyColor ? "Без цвета" : modelData
                            ToolTip.delay: 450
                            background: Rectangle {
                                radius: width/2
                                color: "transparent"
                                border.width: paintSwatch.chosen ? 2 : 0
                                border.color: theme.primary
                                Rectangle {
                                    anchors.fill: parent; anchors.margins: 4
                                    radius: width/2
                                    color: paintSwatch.sample
                                    border.color: paintSwatch.emptyColor ? theme.outline : theme.stateColor(theme.contentOnSurface,0.12)
                                    Ripple {
                                        anchors.fill: parent
                                        clip: true
                                        clipRadius: parent.radius
                                        pressed: paintSwatch.pressed
                                        anchor: paintSwatch
                                        active: paintSwatch.down || paintSwatch.hovered || paintSwatch.visualFocus
                                        color: theme.stateColor(paintSwatch.icon.color,0.12)
                                    }
                                }
                            }
                            onClicked: shapePalette.choose(modelData)
                        }
                    }
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.outlineVariant }
                Label { text: "Свой цвет"; color: theme.contentOnSurfaceVariant; font.pixelSize: 12 }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    TextField {
                        id: customHex
                        Layout.fillWidth: true
                        Layout.minimumWidth: 88
                        placeholderText: "#RRGGBB"
                        selectByMouse: true
                        Material.containerStyle: Material.Outlined
                        validator: RegularExpressionValidator { regularExpression: /#[0-9a-fA-F]{6}/ }
                        onAccepted: if (acceptableInput) shapePalette.choose(text)
                    }
                    M3IconButton {
                        tokens: theme; symbolName: "check"; tip: "Применить цвет"
                        enabled: customHex.acceptableInput
                        onClicked: shapePalette.choose(customHex.text)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Symbol { symbolName: "opacity"; color: theme.contentOnSurfaceVariant; Layout.preferredWidth: 20; Layout.preferredHeight: 20 }
                    Slider {
                        id: opacitySlider
                        Layout.fillWidth: true
                        from: 0; to: 100; stepSize: 1
                        onPressedChanged: if (!pressed && shapePalette.opened) shapePalette.applyOpacity()
                        onMoved: if (!pressed && shapePalette.opened) shapePalette.applyOpacity()
                    }
                    Label { text: Math.round(opacitySlider.value)+"%"; color: theme.contentOnSurface; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight }
                }
                RowLayout {
                    visible: shapePalette.paintMode === "stroke"
                    Layout.fillWidth: true
                    Symbol { symbolName: "line_weight"; color: theme.contentOnSurfaceVariant; Layout.preferredWidth: 22; Layout.preferredHeight: 22 }
                    Slider {
                        id: outlineSlider
                        Layout.fillWidth: true
                        from: 1; to: 16; stepSize: 1
                        onPressedChanged: if (!pressed && shapePalette.opened) canvas.setShapeStrokeWidth(value)
                        onMoved: if (!pressed && shapePalette.opened) canvas.setShapeStrokeWidth(value)
                    }
                    Label { text: Math.round(outlineSlider.value)+" px"; color: theme.contentOnSurface; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight }
                }
            }
        }

        Popup {
            id: inspectorColorPopup
            objectName: "inspectorColorPopup"
            parent: !editingTheme && penSlot === -1 ? inspectorPaletteButton : boardArea
            property bool editingTheme: false
            modal: editingTheme
            property int penSlot: -1
            readonly property color currentInk: editingTheme ? app.themeSeed : penSlot === -1 ? canvas.objectInk : penSlot === -2 ? canvas.rightPenColor : canvas.markerColors[penSlot]
            width: editingTheme ? 288 : 272
            readonly property bool fitsBelow: inspectorPaletteButton.y+inspectorPaletteButton.height+height+16 <= boardArea.height
            x: editingTheme ? (boardArea.width-width)/2 : penSlot !== -1 ? markerPopup.x+markerPopup.width+8 : fitsBelow ? inspectorPaletteButton.width-width : Math.max(8,inspectorPaletteButton.x-width-8)-inspectorPaletteButton.x
            y: editingTheme ? (boardArea.height-height)/2 : penSlot !== -1 ? 8 : fitsBelow ? inspectorPaletteButton.height+8 : Math.max(8,Math.min(inspectorPaletteButton.y,boardArea.height-height-8))-inspectorPaletteButton.y
            padding: editingTheme ? 24 : 16
            focus: true
            // Клик по самой кнопке закрывает меню, любой клик вне неё и меню — тоже.
            closePolicy: editingTheme ? Popup.CloseOnEscape : Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
            property bool requestedOpen: false
            readonly property var colorPresets: ["#F8DD82","#F8B8C6","#C7D5FF","#BCE5CC","#E9CEF7","#FFCEAA","#88A9E9","#64748B","#1D1B20","#FFFFFF","#B13E54","#6750A4"]
            onAboutToShow: requestedOpen=true
            onAboutToHide: requestedOpen=false
            property real hue: 0
            property real saturation: 0
            property real brightness: 1
            property bool preservingEditor: false
            readonly property color pickedColor: Qt.hsva(hue,saturation,brightness,1)
            function fromRgb(color) {
                let r=color.r,g=color.g,b=color.b
                let max=Math.max(r,g,b),min=Math.min(r,g,b),delta=max-min
                let h=0
                if(delta>0) {
                    if(max===r) h=((g-b)/delta)%6
                    else if(max===g) h=(b-r)/delta+2
                    else h=(r-g)/delta+4
                }
                hue=((h/6)%1+1)%1
                saturation=max===0?0:delta/max
                brightness=max
            }
            function rgbFromHex(value) {
                let hex=String(value).trim().replace(/^#/,"")
                if(!/^[0-9a-fA-F]{6}$/.test(hex)) return null
                return Qt.rgba(parseInt(hex.slice(0,2),16)/255,parseInt(hex.slice(2,4),16)/255,parseInt(hex.slice(4,6),16)/255,1)
            }
            function setHex(value, normalize) {
                let color=rgbFromHex(value)
                if(color===null) return false
                fromRgb(color)
                if(normalize) pickerHex.text="#"+String(color).slice(-6).toUpperCase()
                return true
            }
            function updateHex() { pickerHex.text="#"+String(pickedColor).slice(-6).toUpperCase() }
            function chooseSV(x,y) {
                saturation=Math.max(0,Math.min(1,x))
                brightness=1-Math.max(0,Math.min(1,y))
                updateHex()
            }
            function toggle() {
                if(requestedOpen && !editingTheme && penSlot === -1) {close();return}
                editingTheme=false
                penSlot = -1
                // Пока меняем цвет, не выкидываем пользователя из редактора текста.
                preservingEditor=editor.visible
                fromRgb(canvas.objectInk)
                updateHex()
                open()
            }
            function openForTheme() {
                editingTheme=true
                preservingEditor=editor.visible
                fromRgb(currentInk)
                updateHex()
                open()
            }
            function openForPen(slot) {
                editingTheme=false
                penSlot=slot
                fromRgb(currentInk)
                updateHex()
                open()
            }
            function applyPreset(value) {
                if(editingTheme) app.themeSeed=value
                else if(penSlot === -1) canvas.objectInk=value
                else if(penSlot === -2) canvas.rightPenColor=value
                else canvas.setMarkerSlotColor(penSlot,value)
                close()
            }
            function applyColor() {
                let value=rgbFromHex(pickerHex.text)
                if(value===null) return
                applyPreset(value)
            }
            onClosed: {
                if(preservingEditor && editor.visible) editField.forceActiveFocus()
                preservingEditor=false
            }
            background: Rectangle {
                radius: theme.shapeLarge
                color: theme.surfaceContainerHigh
                layer.enabled: true
                layer.effect: RoundedElevationEffect { elevation:3;roundedScale:theme.shapeLarge }
            }
            enter:Transition { NumberAnimation {property:"opacity";from:0;to:1;duration:theme.durationShort} }
            exit:Transition { NumberAnimation {property:"opacity";from:1;to:0;duration:theme.durationShort} }
            Connections {
                target:canvas
                function onChanged() {
                    if(inspectorColorPopup.requestedOpen && !inspectorColorPopup.editingTheme && inspectorColorPopup.penSlot === -1 && !inspectorPaletteButton.enabled) inspectorColorPopup.close()
                }
            }
            contentItem:ColumnLayout {
                spacing:12
                Label {
                    visible: !inspectorColorPopup.editingTheme
                    text: inspectorColorPopup.penSlot === -1 ? "Цвет объектов" : inspectorColorPopup.penSlot === -2 ? "Цвет пера · R" : "Цвет пера · L"
                    color:theme.contentOnSurface
                    font.pixelSize:16;font.weight:Font.Medium
                    Layout.fillWidth:true
                }
                GridLayout {
                    visible: !inspectorColorPopup.editingTheme
                    columns: 6
                    columnSpacing: 4
                    rowSpacing: 4
                    Layout.alignment: Qt.AlignHCenter
                    Repeater {
                        model: inspectorColorPopup.colorPresets
                        delegate: Button {
                            id: swatch
                            objectName: "objectColorPreset" + modelData
                            required property string modelData
                            readonly property color swatchColor: modelData
                            readonly property bool chosen: String(inspectorColorPopup.currentInk).toLowerCase() === modelData.toLowerCase()
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                            padding: 5
                            Accessible.name: "Цвет " + modelData
                            icon.color: {
                                let c = swatchColor
                                return (Math.max(c.r,c.g,c.b) + Math.min(c.r,c.g,c.b)) / 2 > 0.5 ? "#1D1B20" : "#FFFFFF"
                            }
                            display: AbstractButton.IconOnly
                            contentItem: Item {
                                Symbol {
                                    anchors.centerIn:parent
                                    visible:swatch.chosen
                                    symbolName:"check"
                                    width:17;height:17
                                    color:swatch.icon.color
                                }
                            }
                            background: Rectangle {
                                anchors.fill: parent
                                radius: width / 2
                                color: "transparent"
                                border.width: swatch.chosen ? 2 : 0
                                border.color: theme.primary
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    radius: width / 2
                                    color: swatch.modelData
                                    border.width: 1
                                    border.color: theme.stateColor(theme.contentOnSurface, 0.18)
                                    Ripple {
                                        anchors.fill: parent
                                        clip: true
                                        clipRadius: parent.radius
                                        pressed: swatch.pressed
                                        anchor: swatch
                                        active: swatch.down || swatch.hovered || swatch.visualFocus
                                        color: theme.stateColor(swatch.icon.color, 0.10)
                                    }
                                }
                            }
                            focusPolicy: Qt.TabFocus
                            onClicked: inspectorColorPopup.applyPreset(modelData)
                            ToolTip.visible: hovered
                            ToolTip.text: modelData
                            ToolTip.delay: 450
                        }
                    }
                }
                Rectangle { visible: !inspectorColorPopup.editingTheme; Layout.fillWidth:true; Layout.preferredHeight:1; color:theme.outlineVariant }
                RowLayout {
                    Layout.fillWidth:true
                    Label {
                        text: inspectorColorPopup.editingTheme ? "Цвет темы" : "Произвольный цвет"
                        color:theme.contentOnSurface
                        font.pixelSize:16;font.weight:Font.Medium
                        Layout.fillWidth:true
                    }
                    Rectangle {
                        Layout.preferredWidth:28;Layout.preferredHeight:28
                        radius:14;color:inspectorColorPopup.pickedColor;border.color:theme.outline
                    }
                }
                Rectangle {
                    id: saturationField
                    objectName:"saturationField"
                    Layout.preferredWidth:Math.min(240,Math.max(104,boardArea.height-(inspectorColorPopup.editingTheme ? 226 : 320)))
                    Layout.preferredHeight:Layout.preferredWidth
                    Layout.alignment:Qt.AlignHCenter
                    radius:theme.shapeSmall
                    color:Qt.hsva(inspectorColorPopup.hue,1,1,1)
                    // Два градиента поверх оттенка — обычный HSV-квадрат.
                    Rectangle {
                        anchors.fill:parent
                        radius:parent.radius
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop {position:0;color:"#FFFFFF"}
                            GradientStop {position:1;color:Qt.rgba(1,1,1,0)}
                        }
                    }
                    Rectangle {
                        anchors.fill:parent
                        radius:parent.radius
                        gradient:Gradient {
                            GradientStop {position:0;color:Qt.rgba(0,0,0,0)}
                            GradientStop {position:1;color:"#000000"}
                        }
                    }
                    Rectangle {
                        x:inspectorColorPopup.saturation*parent.width-width/2
                        y:(1-inspectorColorPopup.brightness)*parent.height-height/2
                        width:20;height:20;radius:10
                        color:"transparent"
                        border.width:2;border.color:"#FFFFFF"
                        Rectangle {
                            anchors.fill:parent;anchors.margins:2
                            radius:8;color:"transparent";border.width:1.5;border.color:"#25202B"
                        }
                    }
                    MouseArea {
                        anchors.fill:parent
                        hoverEnabled:true
                        cursorShape:Qt.CrossCursor
                        onPressed:(mouse)=>inspectorColorPopup.chooseSV(mouse.x/width,mouse.y/height)
                        onPositionChanged:(mouse)=> {if(pressed) inspectorColorPopup.chooseSV(mouse.x/width,mouse.y/height)}
                    }
                }
                Slider {
                    id: pickerHue
                    objectName:"pickerHue"
                    Layout.fillWidth:true
                    from:0;to:1
                    stepSize:1/360
                    value:inspectorColorPopup.hue
                    Accessible.name:"Оттенок"
                    onMoved: {inspectorColorPopup.hue=value;inspectorColorPopup.updateHex()}
                    background: Rectangle {
                        x:pickerHue.leftPadding;y:pickerHue.topPadding+(pickerHue.availableHeight-height)/2
                        width:pickerHue.availableWidth;height:10;radius:5
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop {position:0;color:"#FF0000"}
                            GradientStop {position:1/6;color:"#FFFF00"}
                            GradientStop {position:2/6;color:"#00FF00"}
                            GradientStop {position:3/6;color:"#00FFFF"}
                            GradientStop {position:4/6;color:"#0000FF"}
                            GradientStop {position:5/6;color:"#FF00FF"}
                            GradientStop {position:1;color:"#FF0000"}
                        }
                    }
                    handle: Rectangle {
                        x:pickerHue.leftPadding+pickerHue.visualPosition*(pickerHue.availableWidth-width)
                        y:pickerHue.topPadding+(pickerHue.availableHeight-height)/2
                        width:22;height:22;radius:11
                        color:Qt.hsva(pickerHue.value,1,1,1)
                        border.width:2;border.color:theme.contentOnSurface
                        Rectangle {anchors.fill:parent;anchors.margins:2;radius:9;color:"transparent";border.color:"#FFFFFF";border.width:1}
                    }
                }
                RowLayout {
                    Layout.fillWidth:true
                    spacing:8
                    TextField {
                        id:pickerHex
                        objectName:"pickerHex"
                        Layout.fillWidth:true
                        Layout.minimumWidth:90
                        placeholderText:"#RRGGBB"
                        selectByMouse:true
                        Material.containerStyle:Material.Outlined
                        validator:RegularExpressionValidator {regularExpression:/#?[0-9a-fA-F]{6}/}
                        onTextEdited:if(acceptableInput) inspectorColorPopup.setHex(text,false)
                        onAccepted:if(acceptableInput) inspectorColorPopup.applyColor()
                    }
                    ActionButton {
                        objectName:"inspectorColorApply"
                        visible: !inspectorColorPopup.editingTheme
                        text:"Применить"
                        appearance:"filled"
                        leftPadding:12;rightPadding:12
                        enabled:pickerHex.acceptableInput
                        onClicked:inspectorColorPopup.applyColor()
                    }
                }
                RowLayout {
                    visible: inspectorColorPopup.editingTheme
                    Layout.alignment: Qt.AlignRight
                    spacing: 8
                    ActionButton {
                        objectName: "themeColorCancel"
                        text: "Отмена"
                        leftPadding: 16;rightPadding: 16
                        onClicked: inspectorColorPopup.close()
                    }
                    ActionButton {
                        objectName: "themeColorApply"
                        text: "Применить"
                        appearance: "filled"
                        leftPadding: 16;rightPadding: 16
                        enabled: pickerHex.acceptableInput
                        onClicked: inspectorColorPopup.applyColor()
                    }
                }
            }
        }
        Tool {
            id: inspectorPaletteButton
            objectName: "inspectorPaletteButton"
            z: 2
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            anchors.topMargin: 72
            width: 48; height: 48
            leftInset:0; rightInset:0; topInset:0; bottomInset:0
            symbolName: "palette"
            tip: "Цвет объектов · " + String(canvas.objectInk).toUpperCase()
            enabled: canvas.selectedKind !== "image"
            selectedState: inspectorColorPopup.requestedOpen && inspectorColorPopup.penSlot === -1
            focusPolicy: Qt.TabFocus
            onClicked: inspectorColorPopup.toggle()
            background: Rectangle {
                radius: width/2
                color: inspectorPaletteButton.selectedState ? theme.secondaryContainer : theme.surfaceContainerLow
                Behavior on color { ColorAnimation { duration: theme.durationShort } }
                layer.enabled: true
                layer.effect: RoundedElevationEffect { elevation:2; roundedScale:24 }
                Ripple {
                    anchors.fill: parent
                    clip: true
                    clipRadius: parent.radius
                    pressed: inspectorPaletteButton.pressed
                    anchor: inspectorPaletteButton
                    active: inspectorPaletteButton.enabled && (inspectorPaletteButton.down || inspectorPaletteButton.hovered || inspectorPaletteButton.visualFocus)
                    color: theme.stateColor(inspectorPaletteButton.foreground,0.10)
                }
            }
            // Маленькая точка показывает текущий цвет объектов, не цвет маркера.
            Rectangle {
                id: inspectorColorPreview
                objectName: "inspectorColorPreview"
                property color currentColor: canvas.objectInk
                readonly property bool customActive: !inspectorColorPopup.colorPresets.some(c => c.toLowerCase() === String(currentColor).toLowerCase())
                anchors.right: parent.right; anchors.bottom: parent.bottom
                anchors.margins: 5
                width:14; height:14; radius:7
                visible: inspectorPaletteButton.enabled
                color: currentColor
                border.width: customActive ? 2 : 1
                border.color: customActive ? theme.primary : theme.outline
            }
        }
        M3Panel {
            tokens: theme
            z: 2
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 16
            padding: 4
            cornerRadius: 28
            RowLayout {
                spacing: 0
                Tool { symbolName: "remove"; tip: "Уменьшить"; onClicked: canvas.zoomBy(1 / 1.2) }
                Label { text: Math.round(canvas.zoom * 100) + "%"; Layout.minimumWidth: 56; horizontalAlignment: Text.AlignHCenter; color: theme.contentOnSurface; font.pixelSize: 14; font.weight: Font.Medium }
                Tool { symbolName: "add"; tip: "Увеличить"; onClicked: canvas.zoomBy(1.2) }
                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: theme.outlineVariant; Layout.leftMargin: 4; Layout.rightMargin: 4 }
                Tool { symbolName: "center_focus_strong"; tip: "Масштаб 100% и начало координат"; onClicked: canvas.home() }
            }
        }
        Label {
            text: "Объектов: " + canvas.count
            color: theme.contentOnSurfaceVariant
            font.pixelSize: 12
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 20
            z: 2
        }
        Item {
            id: editor
            objectName: "inlineEditor"
            visible: false
            z: 1
            property real baseHeight: 40
            readonly property bool freeText: canvas.selectedKind === "text"
            height: freeText ? Math.max(baseHeight, editField.contentHeight + editField.topPadding + editField.bottomPadding) : baseHeight
            function commit() {
                if (!visible) return
                let value = editField.text
                let worldHeight = height / canvas.editorZoom
                visible = false
                canvas.finishTextEdit(value, worldHeight)
            }
            TextEdit {
                id: editField
                objectName: "canvasTextEdit"
                anchors.fill: parent
                font.family: "Segoe UI"
                font.pixelSize: Math.max(1, Math.round((editor.freeText ? 20 : 17) * canvas.editorZoom))
                leftPadding: editor.freeText ? 0 : 10 * canvas.editorZoom
                rightPadding: leftPadding
                topPadding: editor.freeText ? 0 : 9 * canvas.editorZoom
                bottomPadding: topPadding
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                clip: true
                color: {
                    if (editor.freeText) return canvas.selectedColor
                    let c = canvas.selectedColor
                    return (Math.max(c.r,c.g,c.b) + Math.min(c.r,c.g,c.b)) / 2 > 115 / 255 ? "#25232D" : "#FFFFFF"
                }
                selectionColor: theme.primary
                selectedTextColor: theme.contentOnPrimary
                onActiveFocusChanged: if (!activeFocus && editor.visible && !inspectorColorPopup.preservingEditor) editor.commit()
                Keys.onEscapePressed: {
                    editor.visible = false
                    canvas.cancelTextEdit()
                    canvas.forceActiveFocus()
                }
                Keys.onReturnPressed: (event) => {
                    if (event.modifiers & Qt.ControlModifier) {
                        editor.commit()
                        canvas.forceActiveFocus()
                        event.accepted = true
                    } else event.accepted = false
                }
            }
        }
        Rectangle {
            id: toast
            visible: false
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            z: 15
            radius: theme.shapeSmall
            color: theme.inverseSurface
            width: toastLabel.implicitWidth + 32
            height: 48
            Label { id: toastLabel; anchors.centerIn: parent; color: theme.inverseOnSurface; font.pixelSize: 14 }
            Timer { id: toastTimer; interval: 2600; onTriggered: toast.visible = false }
            function show(message) { toastLabel.text = message; visible = true; toastTimer.restart() }
        }
    }
}

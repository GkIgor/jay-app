import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Jay.App

ColumnLayout {
    id: page

    required property ConnectionModel connection
    readonly property bool connected: connection.state === ConnectionModel.Connected

    property var chats: []
    property string selectedChatId: ""
    property var messages: []
    property var drafts: ({})
    property var pendingReplies: ({})
    property var uncertainSends: ({})

    property string operation: ""
    property string operationChat: ""
    property string operationTrace: ""
    property string historyChat: ""
    property bool historyNeeded: false
    property bool listNeeded: false
    property bool listFailed: false
    property string historyNotice: ""
    property string listNotice: ""

    readonly property int maxDraftLength: 4000
    readonly property string draft: drafts[selectedChatId] || ""
    readonly property int pendingReply: pendingReplies[selectedChatId] || 0
    readonly property bool uncertainSend: uncertainSends[selectedChatId] === true
    readonly property bool historyReady: historyChat === selectedChatId && selectedChatId !== ""

    ChatLatency {
        id: latency
        reporting: page.connection.chatLatencySupported
        onReportReady: report => page.connection.latencyReportRequested(report)
    }

    function record(map, chatId, value) {
        const next = Object.assign({}, map)
        if (value)
            next[chatId] = value
        else
            delete next[chatId]
        return next
    }

    function refresh() {
        listNeeded = true
        listFailed = false
        advance()
    }

    function resetHistory() {
        latency.historyReset()
        historyChat = ""
        messages = []
        historyNotice = ""
        historyNeeded = selectedChatId !== ""
        advance()
    }

    function advance() {
        if (!connected || operation !== "")
            return

        if (listNeeded) {
            listNeeded = false
            operation = "list"
            connection.chatListRequested()
        } else if (historyNeeded && selectedChatId !== "") {
            historyNeeded = false
            operation = "history"
            operationChat = selectedChatId
            connection.historyRequested(operationChat, 0)
        }
    }

    function finish() {
        operation = ""
        operationChat = ""
        operationTrace = ""
        advance()
    }

    function send() {
        if (!connected || operation !== "" || !historyReady || uncertainSend ||
                pendingReply || !draft.trim() || draft.length > maxDraftLength)
            return

        operationTrace = latency.start(ChatLatency.Send, selectedChatId, feed)
        historyNotice = ""
        operation = "create"
        operationChat = selectedChatId
        latency.saveStarted(operationChat)
        connection.messageRequested(operationChat, draft.trim(), operationTrace)
    }

    function retryReply() {
        if (!connected || operation !== "" || !historyReady || !pendingReply)
            return

        operationTrace = latency.start(ChatLatency.Retry, selectedChatId, feed)
        historyNotice = ""
        operation = "process"
        operationChat = selectedChatId
        latency.generationStarted(operationChat)
        connection.replyRequested(operationChat, operationTrace, true)
    }

    function scrollToLatest() {
        Qt.callLater(function() { feed.positionViewAtEnd() })
    }

    Component.onCompleted: refresh()
    onSelectedChatIdChanged: {
        latency.notVisible()
        resetHistory()
    }
    onVisibleChanged: if (!visible) latency.notVisible()
    onConnectedChanged: {
        if (connected) {
            listNeeded = true
            resetHistory()
        } else {
            latency.disconnected()
            chats = []
            messages = []
            historyChat = ""
            historyNeeded = selectedChatId !== ""
            listFailed = false
        }
    }

    Connections {
        target: page.connection

        function onChatCreated(id, title) {
            if (page.operation !== "new")
                return

            page.chats = [{ id: id, title: title }].concat(page.chats)
            page.selectedChatId = id
            page.finish()
        }

        function onChatCreateFailed(uncertain) {
            if (page.operation !== "new")
                return

            page.listNotice = uncertain ? qsTr("Creation wasn’t confirmed. Refresh before trying again.")
                                        : qsTr("Could not start a chat.")
            page.finish()
        }

        function onChatsLoaded(chats) {
            if (page.operation !== "list")
                return

            page.chats = chats
            page.listFailed = false
            if (!chats.some(chat => chat.id === page.selectedChatId))
                page.selectedChatId = ""
            page.finish()
        }

        function onChatListFailed() {
            if (page.operation !== "list")
                return

            page.listFailed = page.connected
            page.finish()
        }

        function onMessagesLoaded(chatId, incoming, hasMore, cursor) {
            if (page.operation !== "history" || page.operationChat !== chatId)
                return
            if (page.selectedChatId !== chatId || page.historyNeeded || !page.connected) {
                page.finish()
                return
            }

            page.messages = page.messages.concat(incoming)
            if (hasMore) {
                page.connection.historyRequested(chatId, cursor)
                return
            }

            const savedSequence = page.pendingReplies[chatId] || 0
            if (savedSequence && page.messages.some(message => message.role === 2 && message.sequence > savedSequence))
                page.pendingReplies = page.record(page.pendingReplies, chatId, 0)

            page.historyChat = chatId
            page.scrollToLatest()
            page.finish()
        }

        function onMessageCreated(chatId, message) {
            if (page.operation !== "create" || page.operationChat !== chatId)
                return

            latency.saveFinished(chatId)
            page.drafts = page.record(page.drafts, chatId, "")
            page.pendingReplies = page.record(page.pendingReplies, chatId, message.sequence)
            if (page.selectedChatId === chatId && page.historyReady) {
                page.messages = page.messages.concat([message])
                page.scrollToLatest()
            }

            if (page.connected) {
                page.operation = "process"
                latency.generationStarted(chatId)
                page.connection.replyRequested(chatId, page.operationTrace, false)
            } else {
                page.finish()
            }
        }

        function onChatProcessed(chatId, message) {
            if (page.operation !== "process" || page.operationChat !== chatId)
                return

            latency.generationFinished(chatId)
            page.pendingReplies = page.record(page.pendingReplies, chatId, 0)
            if (page.selectedChatId === chatId && page.historyReady) {
                page.messages = page.messages.concat([message])
                page.scrollToLatest()
                latency.replyApplied(chatId, message.id)
            } else {
                latency.notVisible()
            }
            page.finish()
        }

        function onChatOperationFailed(chatId, uncertain) {
            if (page.operationChat !== chatId)
                return

            latency.failed(chatId)
            if (page.operation === "create" && uncertain)
                page.uncertainSends = page.record(page.uncertainSends, chatId, true)
            if (chatId === page.selectedChatId) {
                if (page.operation === "history")
                    page.historyNotice = qsTr("Could not load history.")
                else if (page.operation === "create" && !uncertain)
                    page.historyNotice = qsTr("Could not send. Your draft is still here.")
            }
            if (page.operation === "process" && uncertain && page.connected)
                page.resetHistory()
            page.finish()
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Label {
            Layout.fillWidth: true
            text: qsTr("Open chats")
            font.pointSize: 18
            color: Theme.text
        }
        ModeButton {
            objectName: "refreshChats"
            text: qsTr("Refresh")
            enabled: page.connected && page.operation === ""
            onClicked: {
                page.listNotice = ""
                page.listNeeded = true
                page.resetHistory()
            }
        }
        ModeButton {
            objectName: "newChat"
            text: qsTr("New")
            enabled: page.connected && page.operation === ""
            onClicked: {
                newTitle.text = ""
                newChatDialog.open()
            }
        }
    }

    Dialog {
        id: newChatDialog
        objectName: "newChatDialog"
        title: qsTr("New chat")
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(320, parent.width - 24)
        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true
        onOpened: newTitle.forceActiveFocus()
        onAccepted: {
            if (!page.connected || page.operation !== "")
                return
            page.listNotice = ""
            page.operation = "new"
            page.connection.newChatRequested(newTitle.text.trim() || qsTr("New chat"))
        }
        TextField {
            id: newTitle
            objectName: "newChatTitle"
            width: parent.width
            placeholderText: qsTr("Chat title (optional)")
            maximumLength: 128
            onAccepted: newChatDialog.accept()
        }
    }

    Label {
        Layout.fillWidth: true
        visible: !page.connected || page.listFailed || !page.chats.length || page.operation === "list" || page.operation === "new" || page.listNotice !== ""
        wrapMode: Text.WordWrap
        color: Theme.mutedText
        text: !page.connected ? qsTr("Connect to Jay to see your chats.")
              : page.operation === "list" ? qsTr("Loading chats…")
              : page.operation === "new" ? qsTr("Starting chat…")
              : page.listNotice !== "" ? page.listNotice
              : page.listFailed ? qsTr("Could not load chats. Try refreshing.")
              : qsTr("No open chats.")
    }

    ListView {
        id: chatList
        objectName: "openChatList"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(90, contentHeight)
        visible: page.chats.length > 0
        clip: true
        spacing: 3
        model: page.chats
        ScrollBar.vertical: ScrollBar {}
        delegate: ModeButton {
            required property var modelData
            width: ListView.view.width
            text: modelData.title || qsTr("Untitled chat")
            selected: page.selectedChatId === modelData.id
            onClicked: page.selectedChatId = modelData.id
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.border
    }

    Label {
        id: status
        objectName: "chatStatus"
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.WordWrap
        color: Theme.mutedText
        text: !page.connected ? ""
              : page.selectedChatId === "" ? qsTr("Select a chat to see its messages.")
              : page.operationChat === page.selectedChatId && page.operation === "create" ? qsTr("Saving message…")
              : page.operationChat === page.selectedChatId && page.operation === "process" ? qsTr("Jay is replying…")
              : page.uncertainSend ? qsTr("Delivery wasn’t confirmed. Review the history before sending again.")
              : page.pendingReply ? qsTr("Message saved. No reply confirmed.")
              : page.draft.length > page.maxDraftLength ? qsTr("Message is too long (max. %1 characters).").arg(page.maxDraftLength)
              : page.historyNotice !== "" ? page.historyNotice
              : !page.historyReady ? qsTr("Loading messages…")
              : !page.messages.length ? qsTr("No messages yet.")
              : ""
    }

    ListView {
        id: feed
        objectName: "messageFeed"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 28
        clip: true
        spacing: 6
        model: page.connected ? page.messages : []
        ScrollBar.vertical: ScrollBar {}
        delegate: Item {
            required property var modelData
            width: ListView.view.width
            height: bubble.height
            Rectangle {
                id: bubble
                width: Math.min(parent.width * 0.88, 640)
                x: modelData.role === 1 ? parent.width - width : 0
                height: words.implicitHeight + 16
                radius: 8
                color: modelData.role === 1 ? Theme.accentShade : Theme.surface
                border.color: Theme.border
                ColumnLayout {
                    id: words
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    spacing: 3
                    Label {
                        Layout.fillWidth: true
                        font.bold: true
                        color: Theme.mutedText
                        text: modelData.role === 1 ? qsTr("You") : modelData.role === 2 ? qsTr("Jay") : qsTr("Message")
                    }
                    Label {
                        id: messageBody
                        readonly property bool tracedReply: latency.replyId !== "" && latency.replyId === modelData.id
                        onTracedReplyChanged: latency.observeReply(messageBody, tracedReply)
                        Component.onCompleted: if (tracedReply) latency.observeReply(messageBody, true)
                        Layout.fillWidth: true
                        color: Theme.text
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: modelData.content
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: page.selectedChatId !== ""
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            TextArea {
                id: composer
                objectName: "chatComposer"
                text: page.draft
                enabled: page.operation !== "create" || page.operationChat !== page.selectedChatId
                readOnly: page.uncertainSend
                placeholderText: qsTr("Write a message")
                placeholderTextColor: Theme.mutedText
                color: Theme.text
                padding: 8
                background: Rectangle {
                    color: Theme.stage
                    radius: 7
                    border.color: composer.activeFocus ? Theme.accent : Theme.border
                }
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                Accessible.name: placeholderText
                onTextChanged: {
                    if (page.selectedChatId !== "" && text !== page.draft)
                        page.drafts = page.record(page.drafts, page.selectedChatId, text)
                }
            }
        }
        ModeButton {
            text: qsTr("Resume draft")
            visible: page.uncertainSend
            enabled: page.connected && page.historyReady && page.operation === ""
            onClicked: page.uncertainSends = page.record(page.uncertainSends, page.selectedChatId, false)
        }
        ModeButton {
            objectName: "retryReply"
            text: qsTr("Retry reply")
            visible: page.pendingReply > 0 && !page.uncertainSend
            enabled: page.connected && page.historyReady && page.operation === ""
            onClicked: page.retryReply()
        }
        ModeButton {
            objectName: "sendMessage"
            text: qsTr("Send")
            primary: true
            visible: !page.pendingReply && !page.uncertainSend
            enabled: page.connected && page.historyReady && page.operation === "" &&
                     !!page.draft.trim() && page.draft.length <= page.maxDraftLength
            onClicked: page.send()
        }
    }
}

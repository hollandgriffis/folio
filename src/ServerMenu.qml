import QtQuick

// The menu of a server in the sidebar: to connect to it, to one of the
// shares it offers (asked of the server as the menu opens), to upload files
// to or download them from a share, or to take it out of the sidebar again.
FolioMenu {
    id: root

    // The sidebar's row for the server: {name, path, icon, detail, host,
    // bookmarked}.
    property var server: ({})
    // Set by the sidebar when the menu opens: whether the pane holds a
    // selection to upload, and whether it's browsing this server's share
    // already — the only place files can be downloaded from.
    property bool hasSelection: false
    property bool canDownload: false

    signal openRequested(var server)
    signal shareRequested(var server, string share)
    signal uploadRequested(var server)
    signal downloadRequested(var server)
    signal forgetRequested(var server)

    // Only an SMB server offers a list of shares to pick from.
    readonly property bool smb: {
        const scheme = String(root.server.path).split("://")[0].toLowerCase()
        return scheme === "smb" || scheme === "cifs"
    }
    readonly property string host: root.smb ? root.server.host : ""
    // The shares answered so far, and whether one is being asked for now.
    readonly property var answered: smb && places.shares[host] !== undefined ? places.shares[host] : []
    readonly property bool asking: smb && places.sharesLoading.includes(host)
    // The row names a share only when its address carries one past the
    // host; a bare server has no share to upload to or download from.
    readonly property bool hasShare: {
        const after = String(root.server.path || "").split("://")[1] || ""
        const slash = after.indexOf("/")
        return slash !== -1 && after.slice(slash + 1).replace(/\/+$/, "").length > 0
    }

    // Opens at the pointer (`at`, in the window), or (from the keyboard)
    // beside the row. The shares are asked of the server as the menu opens,
    // and kept once answered; the submenu fills in as they arrive.
    function show(row, near, at) {
        server = row
        if (smb)
            places.refreshShares(row.host)
        // Menu makes the submenu's entry itself, so whether it shows is set
        // here rather than bound where it's declared.
        for (let i = 0; i < count; ++i) {
            const entry = itemAt(i)
            if (entry && entry.subMenu)
                entry.shown = smb
        }
        openAt(near, at)
        // Highlight the first visible entry, as in the drives' menu.
        currentIndex = (smb && !hasShare) ? 1 : 0
    }

    FolioMenuItem {
        shown: !root.smb || root.hasShare
        text: qsTr("Open")
        onTriggered: root.openRequested(root.server)
    }
    FolioMenu {
        id: sharesMenu
        title: qsTr("Shares")
        Repeater {
            model: root.answered
            FolioMenuItem {
                required property var modelData
                text: modelData
                onTriggered: root.shareRequested(root.server, modelData)
            }
        }
        // While the server is asked, and once it has answered with nothing.
        FolioMenuItem {
            shown: root.asking
            enabled: false
            text: qsTr("Loading…")
        }
        FolioMenuItem {
            shown: !root.asking && root.answered.length === 0 && places.shares[root.host] !== undefined
            enabled: false
            text: qsTr("No shares found")
        }
    }
    // Uploading and downloading need a share named in the row: one to send
    // the selection to, and one the pane is browsing to take files from.
    FolioMenuItem {
        shown: root.smb && root.hasShare && root.canDownload && root.hasSelection
        text: qsTr("Download")
        onTriggered: root.downloadRequested(root.server)
    }
    FolioMenuItem {
        shown: root.smb && root.hasShare && root.hasSelection && !root.canDownload
        text: qsTr("Upload")
        onTriggered: root.uploadRequested(root.server)
    }
    // Coerced to a boolean, so an empty row doesn't leave the binding
    // warning about undefined before show() has run.
    MenuLine { shown: root.smb && !!root.server.bookmarked }
    // Only a server kept in Folio's bookmarks can be taken out of it; one
    // avahi merely found on the network leaves on its own when it goes quiet.
    FolioMenuItem {
        shown: !!root.server.bookmarked
        text: qsTr("Remove from the sidebar")
        onTriggered: root.forgetRequested(root.server)
    }
}
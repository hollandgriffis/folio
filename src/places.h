#pragma once

#include <QFutureWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

struct Disk;

struct FolioBookmark {
    QString uri;
    QString localPath;
    QString label;
};

// The sidebar's own rows: the user's places, pinned folders, views and
// drives (plugins add the rest). Each list is small, so it is handed to QML
// as plain maps rather than a model.
class Places : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    Q_PROPERTY(QVariantList pinned READ pinned NOTIFY changed)
    Q_PROPERTY(QVariantList views READ views NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList servers READ servers NOTIFY changed)
    Q_PROPERTY(QVariantMap mounting READ mounting NOTIFY mountingChanged)
    // The shares each server was asked for and answered (host -> share
    // names), and the hosts being asked right now.
    Q_PROPERTY(QVariantMap shares READ shares NOTIFY sharesChanged)
    Q_PROPERTY(QStringList sharesLoading READ sharesLoading NOTIFY sharesChanged)

public:
    // `home` is overridable for tests; the real home also consults the XDG
    // user-dirs, so renamed or translated folders are found.
    explicit Places(const QString &home = {}, QObject *parent = nullptr);

    QString home() const { return m_home; }
    QVariantList places() const { return m_places; }
    QVariantList pinned() const { return m_pinned; }
    QVariantList views() const { return m_views; }
    QVariantList devices() const { return m_devices; }
    QVariantList servers() const { return m_servers; }
    QVariantMap mounting() const;
    QVariantMap shares() const { return m_shares; }
    QStringList sharesLoading() const { return QStringList(m_sharesLoading.cbegin(), m_sharesLoading.cend()); }
    // Where files downloaded from a server land: the Downloads folder,
    // wherever user-dirs points.
    Q_INVOKABLE QString downloadsFolder() const;

    Q_INVOKABLE void refresh();

    // Pins live in Folio's own JSON bookmark file. On first use, existing GTK
    // bookmarks are imported without changing the source. Returns an empty
    // string, or why it couldn't be pinned. Unpinning emits `failed` if Folio's
    // bookmark file couldn't be saved.
    Q_INVOKABLE QString pin(const QString &path);
    Q_INVOKABLE void unpin(const QString &path);
    Q_INVOKABLE bool isPinned(const QString &path) const;
    // Moves a pin to the row occupied by another pin.
    Q_INVOKABLE bool movePin(const QString &path, const QString &destination);

    // Home's folders can be left out of its section (Hide in the sidebar's
    // menu) and put back (Show in Home in the folder's own menu, in home).
    // Kept by name in ~/.config/folio/hidden-in-home, a JSON array.
    Q_INVOKABLE void hideFromHome(const QString &path);
    Q_INVOKABLE void showInHome(const QString &path);
    Q_INVOKABLE bool hiddenFromHome(const QString &path) const;
    // Asks the server at `host` (an SMB machine's name or address) for the
    // shares it offers, with smbclient, off the UI thread. Answers arrive as
    // `shares` (and `sharesLoading` while one is out); a server that can't be
    // asked, or asks for a password Folio hasn't, is simply left without a
    // list. Already asked and answered hosts are not asked again.
    Q_INVOKABLE void refreshShares(const QString &host);
    // Takes the server kept at `uri` out of Folio's bookmark file, and so
    // out of the sidebar's Servers section. Only a bookmarked server can be
    // taken away; one avahi merely found on the network is simply dropped
    // from the list.
    Q_INVOKABLE void forgetServer(const QString &uri);
    // Feeds the output of `avahi-browse` (a dump of the machines found on
    // the local network) into the Servers section. Public so the parsing
    // can be tested without a live avahi; the app feeds it what the browse
    // process answered.
    void noteDiscoveredServers(const QString &avahiOutput);
    // A folder renamed: its pin (and pins under it), or its place among those
    // hidden from Home, follows it to its new name. Saving either failing says
    // so (failed).
    Q_INVOKABLE void renamed(const QString &from, const QString &to);

    // Lets go of the drive at `path`: ejects it when it can be (so a stick
    // or card is safe to pull out), otherwise unmounts it. Off the UI
    // thread, through UDisks; `failed` says why when it can't.
    Q_INVOKABLE void eject(const QString &path, const QString &expectedIdentity);
    // Whatever shows a folder on the drive mounted at `root` leaves it,
    // before the drive is let go of or changed.
    Q_INVOKABLE void leave(const QString &root);
    // Mounts the drive that's listed but not mounted yet (its row's "volume",
    // its udisks filesystem object path). Off the UI thread, through UDisks,
    // which asks polkit for a password when the drive needs one; `mounted`
    // says where it landed, `failed` why it couldn't.
    Q_INVOKABLE void mount(const QString &volume, const QString &expectedIdentity = {},
                           const QString &expectedVolumeKey = {});

    struct Mount {
        Mount() = default;
        Mount(QString rootPath, QString devicePath, QString filesystemType, QString displayLabel)
            : root(std::move(rootPath)), device(std::move(devicePath)), type(std::move(filesystemType)),
              label(std::move(displayLabel)) {}

        QString root;
        QString device;
        QString type;
        QString label;
        // What UDisks can do with it and the bytes left on it for the user;
        // -1 when that isn't known.
        bool canEject = false;
        bool canUnmount = false;
        qint64 free = -1;
        QString identity;
        QString disk;
        QString filesystem;
        QString volumeKey;
        QStringList mounts;
    };
    // Combines UDisks disks with mounted filesystem details (free space, type,
    // device path), skipping system and ignored disks/partitions while keeping
    // eligible unmatched local block mounts (such as LVM volumes) navigable.
    static QList<Mount> mountsForDisks(const QList<Disk> &disks, const QList<Mount> &mounted,
                                       const QString &systemDevice = {});
    // The physical drives among the mounts, one entry per partition:
    // removable and extra internal disks, never the system's own partitions.
    // Mounted drives say how they're let go of ("release": "eject", "unmount",
    // or empty when they can't be) and how much is free; unmounted filesystems
    // follow with an empty path, no release, and their UDisks "volume" to mount.
    static QVariantList physicalDrives(const QList<Mount> &mounts);

signals:
    void changed();
    // A server's shares were asked for or answered.
    void sharesChanged();
    // A drive is about to be let go of: whatever shows a folder on it
    // leaves, so Folio itself doesn't keep it busy.
    void releasing(const QString &root);
    void failed(const QString &message);
    void mountingChanged();
    // The drive on `volume` (with `identity` and `volumeKey`) finished mounting:
    // `root` is where it landed, or empty if mounting didn't complete with a mount point.
    void mounted(const QString &volume, const QString &root, const QString &identity,
                 const QString &volumeKey);

private:
    friend class PlacesDisksTests;
    void refreshPlaces();
    void refreshDevices();
    // Remote bookmarks (an SMB server's share) read from Folio's bookmark
    // file, each kept as a server row to browse, upload to, and mount.
    void refreshServers();
    // The browsable shares among `smbclient -L`'s answer: the lines of type
    // Disk, by share name.
    static QStringList parseShares(const QString &output);
    // The SMB servers among `avahi-browse -t -p _smb._tcp`'s answer: one
    // `=` line per machine, its name and address as fields.
    static QVariantList parseAvahiServers(const QString &output);
    // Asks avahi which SMB servers are on the local network, off the UI
    // thread, when one is due: never in tests, never twice at once, and
    // never again once it's clear avahi-browse isn't installed.
    void discoverServers();
    void discoveredServers();
    // Every mount and its free space, read off the UI thread: reading them
    // asks each filesystem, and a network one (an NFS or SMB server that's
    // gone away) can take its time answering, or never answer.
    static QList<Mount> readMounts();
    void mountsRead();
    void refreshPinned();
    QString bookmarksPath() const;
    QString legacyBookmarksPath() const;
    QString configPath() const;
    QString hiddenPath() const;
    QStringList readHidden() const;
    bool writeHidden(const QStringList &names);
    QList<FolioBookmark> readBookmarks(bool *ok = nullptr, bool *fromLegacy = nullptr) const;
    bool writeBookmarks(const QList<FolioBookmark> &bookmarks);
    QString userDirectory(int location, const QString &fallback) const;

    QString m_home;
    bool m_realHome;
    QVariantList m_places, m_pinned, m_views, m_devices, m_servers;
    // Shares answered by each server (host -> share names), and the hosts a
    // question is out to right now.
    QVariantMap m_shares;
    QSet<QString> m_sharesLoading;
    // The servers avahi last found on the local network, kept between
    // browses so a poll that finds nothing new leaves the list alone.
    QVariantList m_discovered;
    QProcess m_discovery;
    QTimer m_discoveryTimer;
    // avahi-browse isn't installed (or can't be started): discovery is
    // skipped for good rather than retried on every poll.
    bool m_avahiMissing = false;
    bool m_bookmarkImportFailureReported = false;
    // The names of home's folders left out of its section.
    QStringList m_hidden;
    QTimer m_poll;
    QFutureWatcher<QList<Mount>> m_mounts;
    // Another refresh was asked for while one was reading.
    bool m_rereadMounts = false;
    QSet<QString> m_releasingRoots;
    // Drives with a release in flight, so sibling partition rows of the
    // same disk can't start a second one while the first is pending.
    QSet<QString> m_releasingIdentities;
    // Unmounted filesystems (block object path -> {disk identity, volume key})
    // whose mount is currently in flight, so repeat clicks don't stack.
    struct MountingEntry {
        QString identity;
        QString volumeKey;
    };
    QHash<QString, MountingEntry> m_mounting;
};

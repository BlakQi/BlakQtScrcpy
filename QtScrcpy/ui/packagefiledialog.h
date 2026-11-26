#ifndef PACKAGEFILEDIALOG_H
#define PACKAGEFILEDIALOG_H

#include <QDialog>
#include <QProcess>
#include <QStringList>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

class PackageFileDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PackageFileDialog(const QString &serial, QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;

private:
    enum Operation {
        OpNone,
        OpLoadPackages,
        OpLoadPackagesRoot,
        OpList,
        OpListRunAs,
        OpListRoot,
        OpListChildren,
        OpListChildrenRunAs,
        OpListChildrenRoot,
        OpDownloadPrepare,
        OpDownloadPull,
        OpDownloadPullTemp,
        OpDownloadCleanup,
        OpUploadPush,
        OpUploadApply,
        OpUploadCleanup,
        OpDelete
    };

    void initUI();
    void loadPackages();
    void refreshFiles();
    void goParent();
    void downloadSelected();
    void uploadFile();
    void uploadFolder();
    void uploadPath(const QString &localPath, bool folder);
    void showFileContextMenu(const QPoint &pos);
    void uploadFileToPath(const QString &remoteDir);
    void deleteSelected();
    void deleteNextPath();
    void runAdb(const QStringList &args, Operation operation, const QString &status);
    void onAdbFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void setBusy(bool busy);
    void parsePackages(const QString &output);
    void parseFileList(const QString &output);
    void loadChildren(QTreeWidgetItem *item);
    void requestFileList(const QString &path, Operation operation, const QString &status);
    bool retryFileListWithRunAs(Operation operation, const QString &message);
    bool retryFileListWithRoot(Operation operation, const QString &message);
    bool retryLoadPackagesWithRoot(Operation operation, const QString &message);
    bool prepareDownloadWithRoot();
    bool retryDownloadWithRoot(Operation operation, const QString &message);
    void addFileItems(const QString &output, QTreeWidgetItem *parent);
    QTreeWidgetItem *findItemByRemotePath(const QString &remotePath) const;
    QTreeWidgetItem *findItemByRemotePath(QTreeWidgetItem *parent, const QString &remotePath) const;
    QString findAdbProgram() const;
    QString packageName() const;
    QString packageNameForPath(const QString &path) const;
    QString packagePath() const;
    QString normalizePackagePath(const QString &path) const;
    QString directoryListPath(const QString &path) const;
    QString joinPackagePath(const QString &base, const QString &name) const;
    QString shellQuote(const QString &text) const;
    QString rootShellCommand(const QString &command) const;
    QString selectedName() const;
    QString selectedRemotePath() const;
    QStringList selectedRemotePaths() const;
    QString tempPath(const QString &prefix) const;

private:
    QString m_serial;
    QComboBox *m_packageBox = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QTreeWidget *m_fileTree = nullptr;
    QLabel *m_packageLabel = nullptr;
    QLabel *m_pathLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_loadPackagesBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_parentBtn = nullptr;
    QPushButton *m_downloadBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QPushButton *m_uploadSelectedBtn = nullptr;
    QPushButton *m_uploadFileBtn = nullptr;
    QPushButton *m_uploadFolderBtn = nullptr;
    QProcess *m_process = nullptr;
    Operation m_operation = OpNone;
    QString m_pendingLocalPath;
    QString m_pendingRemotePath;
    QString m_pendingTempPath;
    QStringList m_pendingPreparedNames;
    QString m_pendingDownloadError;
    QString m_pendingName;
    QString m_pendingListParentPath;
    QStringList m_pendingDeletePaths;
    QStringList m_failedDeletePaths;
    int m_deleteTotalCount = 0;
    int m_deleteSuccessCount = 0;
    bool m_pendingUploadFolder = false;
};

#endif // PACKAGEFILEDIALOG_H

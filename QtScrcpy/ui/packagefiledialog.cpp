#include "packagefiledialog.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegExp>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include "config.h"

#ifdef Q_OS_WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {
const char kDefaultPackageName[] = "com.gzandea.andeabookv2";
const char kPreferredPackagePrefix[] = "com.gzandea.";
const char kAndroidDataPath[] = "/sdcard/Android/data";

#ifdef Q_OS_WIN32
QString findRunningAdbPath()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return QString();
    }

    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return QString();
    }

    do {
        if (QString::fromWCharArray(entry.szExeFile).compare("adb.exe", Qt::CaseInsensitive) != 0) {
            continue;
        }

        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) {
            continue;
        }

        wchar_t path[MAX_PATH] = {0};
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) {
            CloseHandle(process);
            CloseHandle(snapshot);
            return QString::fromWCharArray(path, static_cast<int>(size));
        }

        CloseHandle(process);
    } while (Process32NextW(snapshot, &entry));

    CloseHandle(snapshot);
    return QString();
}
#endif
}

PackageFileDialog::PackageFileDialog(const QString &serial, QWidget *parent)
    : QDialog(parent)
    , m_serial(serial)
{
    initUI();
}

void PackageFileDialog::initUI()
{
    setWindowTitle(tr("Package Files"));
    resize(760, 520);

    auto mainLayout = new QVBoxLayout(this);
    auto topLayout = new QGridLayout();
    topLayout->setColumnMinimumWidth(0, 68);
    topLayout->setColumnStretch(0, 0);
    topLayout->setColumnStretch(1, 1);
    topLayout->setColumnStretch(2, 0);

    m_packageLabel = new QLabel(tr("Package:"), this);
    topLayout->addWidget(m_packageLabel, 0, 0);
    m_packageBox = new QComboBox(this);
    m_packageBox->setEditable(true);
    m_packageBox->lineEdit()->setPlaceholderText("com.example.app");
    m_packageBox->setCurrentText(kDefaultPackageName);
    topLayout->addWidget(m_packageBox, 0, 1);

    m_loadPackagesBtn = new QPushButton(tr("刷新包名"), this);
    topLayout->addWidget(m_loadPackagesBtn, 0, 2);

    m_pathLabel = new QLabel(tr("Path:"), this);
    topLayout->addWidget(m_pathLabel, 1, 0);
    m_pathEdit = new QLineEdit(this);
    m_pathEdit->setText(QString("%1/%2").arg(kAndroidDataPath).arg(kDefaultPackageName));
    m_pathEdit->setPlaceholderText(kAndroidDataPath);
    topLayout->addWidget(m_pathEdit, 1, 1, 1, 2);

    mainLayout->addLayout(topLayout);

    auto buttonLayout = new QGridLayout();
    m_refreshBtn = new QPushButton(tr("获取文件"), this);
    m_parentBtn = new QPushButton(tr("上级"), this);
    m_downloadBtn = new QPushButton(tr("下载选中"), this);
    m_uploadFileBtn = new QPushButton(tr("上传文件"), this);
    m_uploadFolderBtn = new QPushButton(tr("上传文件夹"), this);
    m_deleteBtn = new QPushButton(tr("删除选中"), this);
    m_uploadSelectedBtn = new QPushButton(tr("上传选中"), this);
    buttonLayout->addWidget(m_refreshBtn, 0, 0);
    buttonLayout->addWidget(m_parentBtn, 0, 1);
    buttonLayout->addWidget(m_downloadBtn, 0, 2);
    buttonLayout->addWidget(m_deleteBtn, 0, 3);
    buttonLayout->addWidget(m_uploadSelectedBtn, 1, 0);
    buttonLayout->addWidget(m_uploadFileBtn, 1, 1);
    buttonLayout->addWidget(m_uploadFolderBtn, 1, 2);
    mainLayout->addLayout(buttonLayout);

    m_fileTree = new QTreeWidget(this);
    m_fileTree->setHeaderLabels(QStringList() << tr("Name") << tr("Type") << tr("Size"));
    m_fileTree->setRootIsDecorated(true);
    m_fileTree->setAlternatingRowColors(true);
    m_fileTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_fileTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_fileTree->setStyleSheet("QTreeWidget::item:selected { background: #2f80ed; color: white; }"
                              "QTreeWidget::item:selected:!active { background: #2f80ed; color: white; }");
    m_fileTree->header()->setStretchLastSection(false);
    m_fileTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_fileTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_fileTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    mainLayout->addWidget(m_fileTree, 1);

    m_statusLabel = new QLabel(tr("Ready"), this);
    m_statusLabel->setWordWrap(true);
    mainLayout->addWidget(m_statusLabel);

    connect(m_loadPackagesBtn, &QPushButton::clicked, this, &PackageFileDialog::loadPackages);
    connect(m_refreshBtn, &QPushButton::clicked, this, &PackageFileDialog::refreshFiles);
    connect(m_parentBtn, &QPushButton::clicked, this, &PackageFileDialog::goParent);
    connect(m_downloadBtn, &QPushButton::clicked, this, &PackageFileDialog::downloadSelected);
    connect(m_deleteBtn, &QPushButton::clicked, this, &PackageFileDialog::deleteSelected);
    connect(m_uploadSelectedBtn, &QPushButton::clicked, this, [this]() {
        QString remoteDir = packagePath();
        QTreeWidgetItem *item = m_fileTree ? m_fileTree->currentItem() : nullptr;
        if (item && item->data(0, Qt::UserRole + 1).toString() == "d") {
            remoteDir = item->data(0, Qt::UserRole + 2).toString();
        }
        uploadFileToPath(remoteDir);
    });
    connect(m_uploadFileBtn, &QPushButton::clicked, this, &PackageFileDialog::uploadFile);
    connect(m_uploadFolderBtn, &QPushButton::clicked, this, &PackageFileDialog::uploadFolder);
    connect(m_fileTree, &QTreeWidget::customContextMenuRequested, this, &PackageFileDialog::showFileContextMenu);
    connect(m_packageBox, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        m_pathEdit->setText(QString("%1/%2").arg(kAndroidDataPath).arg(packageName()));
        refreshFiles();
    });
    connect(m_fileTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        loadChildren(item);
    });

    QTimer::singleShot(0, this, &PackageFileDialog::loadPackages);
}

void PackageFileDialog::loadPackages()
{
    runAdb(QStringList() << "shell" << "ls" << "-1" << kAndroidDataPath,
           OpLoadPackages,
           tr("Loading packages..."));
}

void PackageFileDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() != QEvent::LanguageChange || !m_fileTree) {
        return;
    }
    setWindowTitle(tr("Package Files"));
    m_packageLabel->setText(tr("Package:"));
    m_pathLabel->setText(tr("Path:"));
    m_loadPackagesBtn->setText(tr("刷新包名"));
    m_refreshBtn->setText(tr("获取文件"));
    m_parentBtn->setText(tr("上级"));
    m_downloadBtn->setText(tr("下载选中"));
    m_deleteBtn->setText(tr("删除选中"));
    m_uploadSelectedBtn->setText(tr("上传选中"));
    m_uploadFileBtn->setText(tr("上传文件"));
    m_uploadFolderBtn->setText(tr("上传文件夹"));
    m_fileTree->setHeaderLabels(QStringList() << tr("Name") << tr("Type") << tr("Size"));
    QTreeWidgetItemIterator it(m_fileTree);
    while (*it) {
        QTreeWidgetItem *item = *it;
        const QString type = item->data(0, Qt::UserRole + 1).toString();
        if (!type.isEmpty()) {
            item->setText(1, type == "d" ? tr("dir") : tr("file"));
        }
        ++it;
    }
    layout()->invalidate();
}

void PackageFileDialog::refreshFiles()
{
    QString path = packagePath();
    m_pathEdit->setText(path);
    m_fileTree->clear();
    requestFileList(path, OpList, tr("Loading files..."));
}

void PackageFileDialog::requestFileList(const QString &path, Operation operation, const QString &status)
{
    m_pendingListParentPath = normalizePackagePath(path);
    runAdb(QStringList() << "shell" << "ls" << "-la" << directoryListPath(m_pendingListParentPath), operation, status);
}

bool PackageFileDialog::retryFileListWithRunAs(Operation operation, const QString &message)
{
    if (operation != OpList && operation != OpListChildren) {
        return false;
    }
    if (!message.contains("Permission denied", Qt::CaseInsensitive)) {
        return false;
    }

    QString pkg = packageNameForPath(m_pendingListParentPath);
    if (pkg.isEmpty()) {
        return false;
    }

    Operation retryOperation = operation == OpList ? OpListRunAs : OpListChildrenRunAs;
    runAdb(QStringList() << "shell" << "run-as" << pkg << "ls" << "-la" << directoryListPath(m_pendingListParentPath),
           retryOperation,
           tr("Loading files with app permission..."));
    return true;
}

bool PackageFileDialog::retryFileListWithRoot(Operation operation, const QString &message)
{
    if (operation != OpList && operation != OpListRunAs
            && operation != OpListChildren && operation != OpListChildrenRunAs) {
        return false;
    }
    if (!message.contains("Permission denied", Qt::CaseInsensitive)
            && !message.contains("not debuggable", Qt::CaseInsensitive)
            && !message.contains("run-as", Qt::CaseInsensitive)) {
        return false;
    }

    Operation retryOperation = (operation == OpList || operation == OpListRunAs)
            ? OpListRoot
            : OpListChildrenRoot;
    QString command = QString("ls -la %1").arg(shellQuote(directoryListPath(m_pendingListParentPath)));
    runAdb(QStringList() << "shell" << rootShellCommand(command),
           retryOperation,
           tr("Loading files with root permission..."));
    return true;
}

bool PackageFileDialog::retryLoadPackagesWithRoot(Operation operation, const QString &message)
{
    if (operation != OpLoadPackages) {
        return false;
    }
    if (!message.contains("Permission denied", Qt::CaseInsensitive)) {
        return false;
    }

    QString command = QString("ls -1 %1").arg(shellQuote(kAndroidDataPath));
    runAdb(QStringList() << "shell" << rootShellCommand(command),
           OpLoadPackagesRoot,
           tr("Loading packages with root permission..."));
    return true;
}

bool PackageFileDialog::prepareDownloadWithRoot()
{
    QStringList remoteSources = m_pendingRemotePath.split("|", Qt::SkipEmptyParts);
    if (remoteSources.isEmpty()) {
        return false;
    }

    m_pendingTempPath = tempPath("download");
    m_pendingPreparedNames.clear();
    m_pendingDownloadError.clear();
    QStringList commands;
    commands << QString("rm -rf %1").arg(shellQuote(m_pendingTempPath));
    commands << QString("mkdir -p %1").arg(shellQuote(m_pendingTempPath));
    for (const QString &source : remoteSources) {
        QString outputName = QFileInfo(source).fileName();
        if (outputName.endsWith(".db", Qt::CaseInsensitive)) {
            outputName += "1";
        }
        m_pendingPreparedNames << outputName;
        QString destination = m_pendingTempPath + "/" + outputName;
        commands << QString("cp -R %1 %2").arg(shellQuote(source), shellQuote(destination));
    }
    commands << QString("chmod -R 0777 %1").arg(shellQuote(m_pendingTempPath));

    runAdb(QStringList() << "shell" << rootShellCommand(commands.join(" && ")),
           OpDownloadPrepare,
           tr("Preparing download with root permission..."));
    return true;
}

bool PackageFileDialog::retryDownloadWithRoot(Operation operation, const QString &message)
{
    if (operation != OpDownloadPull || !message.contains("Permission denied", Qt::CaseInsensitive)) {
        return false;
    }
    return prepareDownloadWithRoot();
}

void PackageFileDialog::loadChildren(QTreeWidgetItem *item)
{
    if (!item || item->data(0, Qt::UserRole + 1).toString() != "d") {
        return;
    }

    QString remotePath = item->data(0, Qt::UserRole + 2).toString();
    if (remotePath.isEmpty()) {
        remotePath = joinPackagePath(packagePath(), item->data(0, Qt::UserRole).toString());
    }
    m_pathEdit->setText(remotePath);
    if (item->data(0, Qt::UserRole + 3).toBool()) {
        item->setExpanded(!item->isExpanded());
        return;
    }

    item->setExpanded(true);
    requestFileList(remotePath, OpListChildren, tr("Loading children..."));
}

void PackageFileDialog::goParent()
{
    QString path = packagePath();
    if (path == kAndroidDataPath || path == "/") {
        return;
    }
    int index = path.lastIndexOf("/");
    m_pathEdit->setText(index < 0 ? "." : path.left(index));
    refreshFiles();
}

void PackageFileDialog::downloadSelected()
{
    QString localDir = QFileDialog::getExistingDirectory(this, tr("select path"));
    if (localDir.isEmpty()) {
        return;
    }

    QString name = selectedName();
    QStringList remoteSources = selectedRemotePaths();
    if (remoteSources.isEmpty()) {
        remoteSources << packagePath();
    }
    QString localName = name;
    if (localName.isEmpty()) {
        localName = QFileInfo(packagePath()).fileName();
    }
    if (localName.isEmpty()) {
        localName = packageName();
    }

    m_pendingLocalPath = localDir;
    m_pendingRemotePath = remoteSources.join("|");
    m_pendingName = localName;
    m_pendingTempPath.clear();
    m_pendingPreparedNames.clear();
    m_pendingDownloadError.clear();

    QDir localDirectory;
    if (!localDirectory.mkpath(m_pendingLocalPath)) {
        m_statusLabel->setText(tr("Cannot create local download directory: %1").arg(m_pendingLocalPath));
        return;
    }

    for (const QString &source : remoteSources) {
        if (source.endsWith(".db", Qt::CaseInsensitive)) {
            prepareDownloadWithRoot();
            return;
        }
    }

    QStringList args;
    args << "pull";
    for (const QString &source : remoteSources) {
        args << source;
    }
    args << m_pendingLocalPath;
    runAdb(args, OpDownloadPull, tr("Downloading..."));
}

void PackageFileDialog::showFileContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_fileTree->itemAt(pos);
    if (item) {
        if (!item->isSelected()) {
            m_fileTree->clearSelection();
            item->setSelected(true);
        }
        m_fileTree->setCurrentItem(item);
    }

    QMenu menu(this);
    QAction *downloadAction = nullptr;
    QAction *deleteAction = nullptr;
    if (item) {
        downloadAction = menu.addAction(tr("下载"));
        deleteAction = menu.addAction(tr("删除"));
    }

    QAction *uploadFileAction = menu.addAction(tr("上传文件"));
    QAction *selectedAction = menu.exec(m_fileTree->viewport()->mapToGlobal(pos));
    if (!selectedAction) {
        return;
    }

    if (selectedAction == downloadAction) {
        downloadSelected();
        return;
    }

    if (selectedAction == deleteAction) {
        deleteSelected();
        return;
    }

    if (selectedAction == uploadFileAction) {
        QString remoteDir = packagePath();
        if (item && item->data(0, Qt::UserRole + 1).toString() == "d") {
            remoteDir = item->data(0, Qt::UserRole + 2).toString();
        }
        uploadFileToPath(remoteDir);
    }
}

void PackageFileDialog::uploadFileToPath(const QString &remoteDir)
{
    QString localPath = QFileDialog::getOpenFileName(this, tr("select file"));
    if (localPath.isEmpty()) {
        return;
    }

    QFileInfo fileInfo(localPath);
    m_pendingUploadFolder = false;
    m_pendingLocalPath = localPath;
    m_pendingName = fileInfo.fileName();
    m_pendingRemotePath = joinPackagePath(remoteDir, m_pendingName);
    m_pendingTempPath = tempPath("upload");
    runAdb(QStringList() << "push" << localPath << m_pendingTempPath, OpUploadPush, tr("Uploading..."));
}

void PackageFileDialog::deleteSelected()
{
    QStringList remotePaths = selectedRemotePaths();
    if (remotePaths.isEmpty()) {
        return;
    }
    QString allowedRoot = QString("%1/").arg(kAndroidDataPath);
    QStringList safeRemotePaths;
    for (const QString &path : remotePaths) {
        QString remotePath = normalizePackagePath(path);
        if (!remotePath.startsWith(allowedRoot)) {
            QMessageBox::warning(this, tr("Delete"), tr("No permission to delete this path."));
            return;
        }
        if (!safeRemotePaths.contains(remotePath)) {
            safeRemotePaths << remotePath;
        }
    }

    auto ret = QMessageBox::question(this,
                                     tr("Delete"),
                                     tr("Delete selected remote file or folder?"),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        return;
    }

    m_pendingDeletePaths = safeRemotePaths;
    m_failedDeletePaths.clear();
    m_deleteTotalCount = m_pendingDeletePaths.size();
    m_deleteSuccessCount = 0;
    m_pendingRemotePath = safeRemotePaths.join("|");
    deleteNextPath();
}

void PackageFileDialog::deleteNextPath()
{
    if (m_pendingDeletePaths.isEmpty()) {
        setBusy(false);
        if (m_failedDeletePaths.isEmpty()) {
            m_statusLabel->setText(tr("Deleted %1 item(s)").arg(m_deleteSuccessCount));
        } else {
            m_statusLabel->setText(tr("Deleted %1/%2 item(s), failed %3")
                                           .arg(m_deleteSuccessCount)
                                           .arg(m_deleteTotalCount)
                                           .arg(m_failedDeletePaths.size()));
            QMessageBox::warning(this,
                                 tr("Delete"),
                                 tr("Some paths failed to delete:\n%1").arg(m_failedDeletePaths.join("\n")));
        }
        refreshFiles();
        return;
    }

    QString remotePath = m_pendingDeletePaths.takeFirst();
    m_pendingRemotePath = remotePath;
    int currentIndex = m_deleteTotalCount - m_pendingDeletePaths.size();
    runAdb(QStringList() << "shell" << "rm" << "-rf" << remotePath,
           OpDelete,
           tr("Deleting %1/%2...").arg(currentIndex).arg(m_deleteTotalCount));
}

void PackageFileDialog::uploadFile()
{
    QString localPath = QFileDialog::getOpenFileName(this, tr("select file"));
    uploadPath(localPath, false);
}

void PackageFileDialog::uploadFolder()
{
    QString localPath = QFileDialog::getExistingDirectory(this, tr("select path"));
    uploadPath(localPath, true);
}

void PackageFileDialog::uploadPath(const QString &localPath, bool folder)
{
    QString pkg = packageName();
    if (pkg.isEmpty()) {
        QMessageBox::warning(this, tr("Package Files"), tr("Please input package name"));
        return;
    }
    if (localPath.isEmpty()) {
        return;
    }

    QFileInfo fileInfo(localPath);
    m_pendingUploadFolder = folder;
    m_pendingLocalPath = localPath;
    m_pendingName = fileInfo.fileName();
    m_pendingRemotePath = joinPackagePath(packagePath(), m_pendingName);
    m_pendingTempPath = tempPath(folder ? "upload_dir" : "upload");

    runAdb(QStringList() << "push" << localPath << m_pendingTempPath, OpUploadPush, tr("Uploading..."));
}

void PackageFileDialog::runAdb(const QStringList &args, Operation operation, const QString &status)
{
    if (m_process) {
        m_statusLabel->setText(tr("Busy"));
        return;
    }

    QString adbProgram = findAdbProgram();
    if (adbProgram.isEmpty()) {
        QMessageBox::warning(this, tr("Package Files"), tr("adb not found"));
        return;
    }
    if (m_serial.isEmpty()) {
        QMessageBox::warning(this, tr("Package Files"), tr("No device selected"));
        return;
    }

    QStringList adbArgs;
    adbArgs << "-s" << m_serial;
    adbArgs << args;

    m_process = new QProcess(this);
    m_operation = operation;
    setBusy(true);
    m_statusLabel->setText(status);
    connect(m_process, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, &PackageFileDialog::onAdbFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_process) {
            return;
        }
        m_process->deleteLater();
        m_process = nullptr;
        m_operation = OpNone;
        setBusy(false);
        m_statusLabel->setText(tr("adb start failed"));
    });
    m_process->start(adbProgram, adbArgs);
}

void PackageFileDialog::onAdbFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!m_process) {
        return;
    }

    QProcess *process = m_process;
    QString output = QString::fromUtf8(process->readAllStandardOutput());
    QString error = QString::fromUtf8(process->readAllStandardError());
    Operation operation = m_operation;
    m_process = nullptr;
    m_operation = OpNone;
    process->deleteLater();

    bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
    if (!success) {
        if (operation == OpDelete && m_deleteTotalCount > 0) {
            if (!m_pendingRemotePath.isEmpty()) {
                m_failedDeletePaths << m_pendingRemotePath;
            }
            deleteNextPath();
            return;
        }

        setBusy(false);
        QString message = error.trimmed();
        if (message.isEmpty()) {
            message = output.trimmed();
        }
        if (retryLoadPackagesWithRoot(operation, message)) {
            return;
        }
        if (retryFileListWithRunAs(operation, message)) {
            return;
        }
        if (retryFileListWithRoot(operation, message)) {
            return;
        }
        if (retryDownloadWithRoot(operation, message)) {
            return;
        }
        if (operation == OpDownloadPullTemp && !m_pendingTempPath.isEmpty()) {
            m_pendingDownloadError = message;
            QString command = QString("rm -rf %1").arg(shellQuote(m_pendingTempPath));
            runAdb(QStringList() << "shell" << rootShellCommand(command),
                   OpDownloadCleanup,
                   tr("Cleaning download temp files..."));
            return;
        }
        if (operation == OpDownloadCleanup) {
            m_pendingTempPath.clear();
            if (m_pendingDownloadError.isEmpty()) {
                m_statusLabel->setText(tr("Downloaded, but failed to clean device temp files: %1").arg(message));
            } else {
                m_statusLabel->setText(tr("Download failed: %1").arg(m_pendingDownloadError));
                m_pendingDownloadError.clear();
            }
            return;
        }
        if (message.isEmpty()) {
            message = tr("Failed. Check package name, debuggable flag and path.");
        } else if (operation == OpListRoot || operation == OpListChildrenRoot || operation == OpLoadPackagesRoot) {
            message = tr("Permission denied. Root permission is unavailable or was not granted: %1")
                              .arg(message);
        } else if (operation == OpListRunAs || operation == OpListChildrenRunAs) {
            message = tr("Permission denied. The app is not debuggable and root fallback failed: %1")
                              .arg(message);
        }
        m_statusLabel->setText(message);
        return;
    }

    switch (operation) {
    case OpLoadPackages:
    case OpLoadPackagesRoot:
        setBusy(false);
        parsePackages(output);
        if (!m_process) {
            m_statusLabel->setText(tr("Packages loaded"));
        }
        break;
    case OpList:
    case OpListRunAs:
    case OpListRoot:
        parseFileList(output);
        setBusy(false);
        m_statusLabel->setText(tr("Loaded"));
        break;
    case OpListChildren:
    case OpListChildrenRunAs:
    case OpListChildrenRoot: {
        QTreeWidgetItem *parent = findItemByRemotePath(m_pendingListParentPath);
        addFileItems(output, parent);
        if (parent) {
            parent->setData(0, Qt::UserRole + 3, true);
            parent->setExpanded(true);
        }
        setBusy(false);
        m_statusLabel->setText(tr("Loaded"));
        break;
    }
    case OpDownloadPrepare:
    {
        QStringList args;
        args << "pull";
        for (const QString &name : m_pendingPreparedNames) {
            args << m_pendingTempPath + "/" + name;
        }
        if (m_pendingPreparedNames.size() == 1) {
            args << QDir(m_pendingLocalPath).filePath(m_pendingPreparedNames.first());
        } else {
            args << QDir::toNativeSeparators(m_pendingLocalPath);
        }
        runAdb(args, OpDownloadPullTemp, tr("Downloading prepared files..."));
        break;
    }
    case OpDownloadPull:
        setBusy(false);
        m_statusLabel->setText(tr("Downloaded"));
        break;
    case OpDownloadPullTemp:
        m_pendingDownloadError.clear();
        runAdb(QStringList() << "shell"
                             << rootShellCommand(QString("rm -rf %1").arg(shellQuote(m_pendingTempPath))),
               OpDownloadCleanup,
               tr("Cleaning download temp files..."));
        break;
    case OpDownloadCleanup:
        m_pendingTempPath.clear();
        m_pendingPreparedNames.clear();
        setBusy(false);
        if (m_pendingDownloadError.isEmpty()) {
            m_statusLabel->setText(tr("Downloaded"));
        } else {
            m_statusLabel->setText(tr("Download failed: %1").arg(m_pendingDownloadError));
            m_pendingDownloadError.clear();
        }
        break;
    case OpUploadPush:
        if (m_pendingUploadFolder) {
            runAdb(QStringList() << "shell" << "cp" << "-R" << m_pendingTempPath << m_pendingRemotePath,
                   OpUploadApply,
                   tr("Applying upload..."));
        } else {
            runAdb(QStringList() << "shell" << "cp" << "-f" << m_pendingTempPath << m_pendingRemotePath,
                   OpUploadApply,
                   tr("Applying upload..."));
        }
        break;
    case OpUploadApply:
        runAdb(QStringList() << "shell" << "rm" << "-rf" << m_pendingTempPath,
               OpUploadCleanup,
               tr("Cleaning upload..."));
        break;
    case OpUploadCleanup:
        setBusy(false);
        m_pendingTempPath.clear();
        m_statusLabel->setText(tr("Uploaded"));
        refreshFiles();
        break;
    case OpDelete:
        ++m_deleteSuccessCount;
        deleteNextPath();
        break;
    default:
        setBusy(false);
        break;
    }
}

void PackageFileDialog::setBusy(bool busy)
{
    m_loadPackagesBtn->setEnabled(!busy);
    m_refreshBtn->setEnabled(!busy);
    m_parentBtn->setEnabled(!busy);
    m_downloadBtn->setEnabled(!busy);
    m_deleteBtn->setEnabled(!busy);
    m_uploadSelectedBtn->setEnabled(!busy);
    m_uploadFileBtn->setEnabled(!busy);
    m_uploadFolderBtn->setEnabled(!busy);
}

void PackageFileDialog::parsePackages(const QString &output)
{
    QString current = packageName();
    m_packageBox->clear();
    QStringList preferredPackages;
    QStringList otherPackages;
    QStringList lines = output.split(QRegExp("[\r\n]"), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        QString item = line.trimmed();
        if (item.contains("Permission denied", Qt::CaseInsensitive)
                || item.contains("No such file", Qt::CaseInsensitive)
                || item.contains("cannot", Qt::CaseInsensitive)) {
            continue;
        }
        if (item.startsWith("package:")) {
            item = item.mid(QString("package:").length());
        }
        if (item.contains("/")) {
            item = item.mid(item.lastIndexOf("/") + 1);
        }
        if (item.isEmpty()) {
            continue;
        }
        if (item.startsWith(kPreferredPackagePrefix)) {
            preferredPackages << item;
        } else {
            otherPackages << item;
        }
    }
    preferredPackages.removeDuplicates();
    otherPackages.removeDuplicates();
    preferredPackages.sort();
    otherPackages.sort();

    QStringList packages = preferredPackages + otherPackages;
    QString targetPackage = current.isEmpty() ? QString(kDefaultPackageName) : current;
    if (!packages.contains(kDefaultPackageName)) {
        packages.prepend(kDefaultPackageName);
    }
    packages.removeDuplicates();
    m_packageBox->addItems(packages);

    if (!packages.contains(targetPackage) && packages.contains(kDefaultPackageName)) {
        targetPackage = kDefaultPackageName;
    } else if (!packages.contains(targetPackage) && !packages.isEmpty()) {
        targetPackage = packages.first();
    }
    if (!targetPackage.isEmpty()) {
        m_packageBox->setCurrentText(targetPackage);
        m_pathEdit->setText(QString("%1/%2").arg(kAndroidDataPath).arg(targetPackage));
        refreshFiles();
    }
}

void PackageFileDialog::parseFileList(const QString &output)
{
    m_fileTree->clear();
    addFileItems(output, nullptr);
}

void PackageFileDialog::addFileItems(const QString &output, QTreeWidgetItem *parent)
{
    if (parent) {
        parent->takeChildren();
    }

    QStringList lines = output.split(QRegExp("[\r\n]"), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        QString type;
        QString size;
        QString name;
        QString remotePath;

        QStringList tabParts = line.split("\t");
        if (tabParts.size() >= 3) {
            type = tabParts.takeFirst();
            size = tabParts.takeFirst();
            name = tabParts.takeFirst();
            remotePath = tabParts.isEmpty() ? joinPackagePath(m_pendingListParentPath, name) : tabParts.join("\t");
        } else {
            QString trimmed = line.trimmed();
            if (trimmed.isEmpty() || trimmed.startsWith("total ") || trimmed.contains("Permission denied", Qt::CaseInsensitive)) {
                continue;
            }
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
            QStringList parts = trimmed.split(QRegExp("\\s+"), Qt::SkipEmptyParts);
#else
            QStringList parts = trimmed.split(QRegExp("\\s+"), QString::SkipEmptyParts);
#endif
            if (parts.size() < 7) {
                continue;
            }
            QString permissions = parts.value(0);
            if (permissions.isEmpty()) {
                continue;
            }
            type = permissions.startsWith("d") ? "d" : "f";
            size = parts.value(4);
            name = parts.mid(7).join(" ");
            if (name.contains(" -> ")) {
                name = name.left(name.indexOf(" -> "));
            }
            remotePath = joinPackagePath(m_pendingListParentPath, name);
        }

        if (name.isEmpty() || name == "." || name == "..") {
            continue;
        }

        QTreeWidgetItem *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_fileTree);
        item->setText(0, name);
        item->setText(1, type == "d" ? tr("dir") : tr("file"));
        item->setText(2, size);
        item->setData(0, Qt::UserRole, name);
        item->setData(0, Qt::UserRole + 1, type);
        item->setData(0, Qt::UserRole + 2, remotePath);
        if (type == "d") {
            item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
    }
}

QTreeWidgetItem *PackageFileDialog::findItemByRemotePath(const QString &remotePath) const
{
    QString normalized = normalizePackagePath(remotePath);
    for (int i = 0; i < m_fileTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *found = findItemByRemotePath(m_fileTree->topLevelItem(i), normalized);
        if (found) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem *PackageFileDialog::findItemByRemotePath(QTreeWidgetItem *parent, const QString &remotePath) const
{
    if (!parent) {
        return nullptr;
    }
    if (normalizePackagePath(parent->data(0, Qt::UserRole + 2).toString()) == remotePath) {
        return parent;
    }
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem *found = findItemByRemotePath(parent->child(i), remotePath);
        if (found) {
            return found;
        }
    }
    return nullptr;
}

QString PackageFileDialog::findAdbProgram() const
{
    QStringList potentialPaths;
    potentialPaths << Config::getInstance().getAdbPath()
                   << QString::fromLocal8Bit(qgetenv("QTSCRCPY_ADB_PATH"))
#ifdef Q_OS_WIN32
                   << findRunningAdbPath()
                   << QStandardPaths::findExecutable("adb.exe")
                   << QCoreApplication::applicationDirPath() + "/adb.exe"
#else
                   << QStandardPaths::findExecutable("adb")
                   << QCoreApplication::applicationDirPath() + "/adb"
#endif
                   ;

    for (const QString &path : potentialPaths) {
        QFileInfo fileInfo(path);
        if (!path.isEmpty() && fileInfo.isFile()) {
            return path;
        }
    }
    return "";
}

QString PackageFileDialog::packageName() const
{
    return m_packageBox ? m_packageBox->currentText().trimmed() : QString();
}

QString PackageFileDialog::packageNameForPath(const QString &path) const
{
    QString normalized = normalizePackagePath(path);
    QString root = QString("%1/").arg(kAndroidDataPath);
    if (!normalized.startsWith(root)) {
        return packageName();
    }
    QString rest = normalized.mid(root.length());
    int slash = rest.indexOf("/");
    QString pkg = slash < 0 ? rest : rest.left(slash);
    return pkg.trimmed();
}

QString PackageFileDialog::packagePath() const
{
    return normalizePackagePath(m_pathEdit ? m_pathEdit->text() : QString());
}

QString PackageFileDialog::normalizePackagePath(const QString &path) const
{
    QString cleaned = path.trimmed();
    cleaned.replace("\\", "/");
    if (cleaned.isEmpty()) {
        return kAndroidDataPath;
    }

    bool absolute = cleaned.startsWith("/");
    QStringList parts = cleaned.split("/", Qt::SkipEmptyParts);
    QStringList normalized;
    for (const QString &part : parts) {
        if (part == ".") {
            continue;
        }
        if (part == "..") {
            if (!normalized.isEmpty()) {
                normalized.removeLast();
            }
            continue;
        }
        normalized << part;
    }
    if (normalized.isEmpty()) {
        return absolute ? QString("/") : QString(".");
    }
    QString result = normalized.join("/");
    return absolute ? "/" + result : result;
}

QString PackageFileDialog::directoryListPath(const QString &path) const
{
    QString normalized = normalizePackagePath(path);
    if (normalized.endsWith("/")) {
        return normalized + ".";
    }
    return normalized + "/.";
}

QString PackageFileDialog::joinPackagePath(const QString &base, const QString &name) const
{
    QString normalizedBase = normalizePackagePath(base);
    QString normalizedName = normalizePackagePath(name);
    if (normalizedName.startsWith("/")) {
        return normalizedName;
    }
    if (normalizedBase == "/") {
        return "/" + normalizedName;
    }
    if (normalizedBase == ".") {
        return normalizedName;
    }
    return normalizePackagePath(normalizedBase + "/" + normalizedName);
}

QString PackageFileDialog::shellQuote(const QString &text) const
{
    QString quoted = text;
    quoted.replace("'", "'\\''");
    return "'" + quoted + "'";
}

QString PackageFileDialog::rootShellCommand(const QString &command) const
{
    return QString("su 0 sh -c %1").arg(shellQuote(command));
}

QString PackageFileDialog::selectedName() const
{
    QTreeWidgetItem *item = m_fileTree ? m_fileTree->currentItem() : nullptr;
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

QString PackageFileDialog::selectedRemotePath() const
{
    QTreeWidgetItem *item = m_fileTree ? m_fileTree->currentItem() : nullptr;
    return item ? item->data(0, Qt::UserRole + 2).toString() : QString();
}

QStringList PackageFileDialog::selectedRemotePaths() const
{
    QStringList paths;
    if (!m_fileTree) {
        return paths;
    }

    const auto items = m_fileTree->selectedItems();
    for (QTreeWidgetItem *item : items) {
        QString path = item->data(0, Qt::UserRole + 2).toString();
        if (!path.isEmpty() && !paths.contains(path)) {
            paths << path;
        }
    }
    return paths;
}

QString PackageFileDialog::tempPath(const QString &prefix) const
{
    return QString("/data/local/tmp/qtscrcpy_%1_%2")
            .arg(prefix)
            .arg(QRandomGenerator::global()->generate());
}

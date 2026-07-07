#include "filehandler.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>

FileHandler::FileHandler(QObject *parent) : QObject(parent)
{
}

FileHandler::~FileHandler() {}

void FileHandler::onPushFileRequest(const QString &serial, const QString &file, const QString &devicePath)
{
    qsc::AdbProcess* adb = new qsc::AdbProcess;
    bool isApk = false;
    connect(adb, &qsc::AdbProcess::adbProcessResult, this, [this, adb, isApk](qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        onAdbProcessResult(adb, isApk, processResult);
    });

    adb->push(serial, file, devicePath);
}

void FileHandler::onInstallApkRequest(const QString &serial, const QString &apkFile)
{
    qsc::AdbProcess* adb = new qsc::AdbProcess;
    bool isApk = true;
    connect(adb, &qsc::AdbProcess::adbProcessResult, this, [this, adb, isApk](qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        onAdbProcessResult(adb, isApk, processResult);
    });

    QString installPath = prepareApkPath(apkFile);
    if (installPath.isEmpty()) {
        emit fileHandlerResult(FAR_ERROR_EXEC, isApk);
        adb->deleteLater();
        return;
    }
    if (installPath != apkFile) {
        m_tempApkFiles.insert(adb, installPath);
    }
    adb->install(serial, installPath);
}

void FileHandler::onAdbProcessResult(qsc::AdbProcess *adb, bool isApk, qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    switch (processResult) {
    case qsc::AdbProcess::AER_ERROR_START:
    case qsc::AdbProcess::AER_ERROR_EXEC:
    case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
        emit fileHandlerResult(FAR_ERROR_EXEC, isApk);
        if (m_tempApkFiles.contains(adb)) {
            QFile::remove(m_tempApkFiles.take(adb));
        }
        adb->deleteLater();
        break;
    case qsc::AdbProcess::AER_SUCCESS_EXEC:
        emit fileHandlerResult(FAR_SUCCESS_EXEC, isApk);
        if (m_tempApkFiles.contains(adb)) {
            QFile::remove(m_tempApkFiles.take(adb));
        }
        adb->deleteLater();
        break;
    default:
        break;
    }
}

QString FileHandler::prepareApkPath(const QString &apkFile)
{
    QFileInfo fileInfo(apkFile);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        return QString();
    }

    if (fileInfo.suffix().compare("apk", Qt::CaseInsensitive) == 0) {
        return apkFile;
    }

    QString tempName = QString("%1_%2.apk")
            .arg(fileInfo.completeBaseName().isEmpty() ? QString("install") : fileInfo.completeBaseName())
            .arg(QRandomGenerator::global()->generate());
    QString tempPath = QDir::temp().filePath(tempName);
    QFile::remove(tempPath);
    if (!QFile::copy(apkFile, tempPath)) {
        return QString();
    }
    return tempPath;
}

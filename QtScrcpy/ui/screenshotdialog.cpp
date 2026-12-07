#include "screenshotdialog.h"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../util/config.h"

ScreenshotDialog::ScreenshotDialog(QWidget *parent, const QString &serial)
    : QDialog(parent),
      m_serial(serial)
{
    setWindowTitle(tr("Screenshot"));
    setWindowModality(Qt::NonModal);
    setAttribute(Qt::WA_DeleteOnClose);
    setMinimumWidth(480);

    m_directoryEdit = new QLineEdit(this);
    m_directoryEdit->setClearButtonEnabled(true);
    m_directoryEdit->setToolTip(tr("Screenshot save folder"));

    QString savePath = Config::getInstance().getScreenshotPath();
    if (savePath.isEmpty()) {
        savePath = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (savePath.isEmpty()) {
            savePath = QDir::homePath();
        }
    }
    m_directoryEdit->setText(QDir::toNativeSeparators(savePath));

    auto *browseButton = new QPushButton(tr("Browse..."), this);
    auto *directoryRow = new QWidget(this);
    auto *directoryLayout = new QHBoxLayout(directoryRow);
    directoryLayout->setContentsMargins(0, 0, 0, 0);
    directoryLayout->addWidget(m_directoryEdit, 1);
    directoryLayout->addWidget(browseButton);

    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setText(QString("screenshot_%1").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")));
    m_nameEdit->setClearButtonEnabled(true);
    m_nameEdit->selectAll();
    m_nameEdit->setFocus();

    auto *formLayout = new QFormLayout;
    formLayout->addRow(tr("Save folder"), directoryRow);
    formLayout->addRow(tr("File name"), m_nameEdit);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_captureButton = new QPushButton(tr("Take screenshot"), this);
    m_captureButton->setDefault(true);

    auto *buttonLayout = new QHBoxLayout;
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_captureButton);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addLayout(formLayout);
    mainLayout->addWidget(m_statusLabel);
    mainLayout->addLayout(buttonLayout);

    connect(browseButton, &QPushButton::clicked, this, &ScreenshotDialog::browseDirectory);
    connect(m_captureButton, &QPushButton::clicked, this, &ScreenshotDialog::takeScreenshot);
    connect(m_directoryEdit, &QLineEdit::editingFinished, this, [this]() {
        const QString path = m_directoryEdit->text().trimmed();
        if (!path.isEmpty()) {
            Config::getInstance().setScreenshotPath(path);
        }
    });
}

void ScreenshotDialog::browseDirectory()
{
    if (m_directoryDialog) {
        m_directoryDialog->raise();
        m_directoryDialog->activateWindow();
        return;
    }

    auto *dialog = new QFileDialog(this, tr("Choose screenshot folder"), m_directoryEdit->text());
    dialog->setOption(QFileDialog::DontUseNativeDialog);
    dialog->setOption(QFileDialog::ShowDirsOnly);
    dialog->setFileMode(QFileDialog::Directory);
    dialog->setWindowModality(Qt::NonModal);
    m_directoryDialog = dialog;

    connect(dialog, &QFileDialog::fileSelected, this, [this](const QString &path) {
        m_directoryEdit->setText(QDir::toNativeSeparators(path));
        Config::getInstance().setScreenshotPath(path);
    });
    connect(dialog, &QFileDialog::finished, dialog, &QObject::deleteLater);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void ScreenshotDialog::takeScreenshot()
{
    const QString path = m_directoryEdit->text().trimmed();
    QString name = m_nameEdit->text().trimmed();
    if (path.isEmpty()) {
        m_statusLabel->setText(tr("Choose a save folder."));
        return;
    }
    if (name.isEmpty() || name == "." || name == ".." || name.endsWith('.') || name.endsWith(' ')) {
        m_statusLabel->setText(tr("Enter a valid file name."));
        return;
    }
    for (const QChar character : name) {
        if (character.unicode() < 32 || QStringLiteral("<>:\"/\\|?*").contains(character)) {
            m_statusLabel->setText(tr("Enter a valid file name."));
            return;
        }
    }

    if (QFileInfo(name).suffix().isEmpty()) {
        name += ".png";
    } else if (!name.endsWith(".png", Qt::CaseInsensitive)) {
        m_statusLabel->setText(tr("Screenshots are saved as PNG files."));
        return;
    }

    QDir directory;
    if (!directory.mkpath(path)) {
        m_statusLabel->setText(tr("Could not create the save folder."));
        return;
    }

    const QString filePath = QDir(path).absoluteFilePath(name);
    if (QFileInfo::exists(filePath)) {
        m_statusLabel->setText(tr("A file with this name already exists."));
        return;
    }

    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        m_statusLabel->setText(tr("The device is not connected."));
        return;
    }

    Config::getInstance().setScreenshotPath(path);
    m_pendingFilePath = filePath;
    m_captureButton->setEnabled(false);
    m_statusLabel->setText(tr("Capturing..."));

    QObject::disconnect(m_screenshotConnection);
    m_screenshotConnection = connect(device.data(), &qsc::IDevice::screenshotSaved,
                                     this, [this](const QString &savedPath, bool success) {
        if (savedPath != m_pendingFilePath) {
            return;
        }
        m_captureButton->setEnabled(true);
        m_statusLabel->setText(success
                                    ? tr("Saved to: %1").arg(savedPath)
                                    : tr("Could not save the screenshot."));
    });
    device->screenshotToFile(filePath);
}

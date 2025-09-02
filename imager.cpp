#include "imager.h"
#include "ui_imager.h"

Imager::Imager(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Imager)
    , discoveryAgent(new QBluetoothDeviceDiscoveryAgent(this))
{
    ui->setupUi(this);
    ui->deviceList->clear();

    connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered,
            this, &Imager::deviceDiscovered);
    connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished,
            this, &Imager::scanFinished);
    connect(ui->scanButton, &QPushButton::clicked, this, &Imager::scanButtonClicked);
    connect(ui->deviceList, &QListWidget::itemDoubleClicked,
            this, &Imager::connectToDevice);
    connect(ui->saveButton, &QPushButton::clicked, this, &Imager::saveButtonClicked);


    qRegisterMetaType<QBluetoothDeviceInfo>();

    x = 0;
    y = 0;

    save = false;
    serial = 1;

    img = new QImage(188, 120, QImage::Format_RGB888);
    img->fill(Qt::white);

    QPixmap pix = QPixmap::fromImage(*img);
    ui->imageLabel->setPixmap(pix.scaled(ui->imageLabel->size(),
                                         Qt::IgnoreAspectRatio,  // 不保持比例，直接拉伸填充
                                         Qt::SmoothTransformation)); // 平滑缩放
}

Imager::~Imager()
{
    delete ui;
}

void Imager::scanButtonClicked(){
    ui->deviceList->clear();
    discoveryAgent->start();
    ui->scanButton->setEnabled(false);

    QTimer::singleShot(10000, this, [this]() {
        ui->scanButton->setEnabled(true);
        discoveryAgent->stop();
    });
}

void Imager::saveButtonClicked(){
    ui->saveButton->setDisabled(true);
    QMessageBox::information(this, "保存图像","开始保存图像");
    save = true;
    serial = 1;
}

void Imager::deviceDiscovered(const QBluetoothDeviceInfo &info){
    QString label = QString("%1 (%2)")
    .arg(info.name().isEmpty() ? QStringLiteral("Unknown") : info.name(), info.address().toString());
    QListWidgetItem *item = new QListWidgetItem(label, ui->deviceList);
    // Optionally store the QBluetoothDeviceInfo in item->data
    item->setData(Qt::UserRole, QVariant::fromValue(info));
}

void Imager::scanFinished() {
    return;
}

void Imager::connectToDevice(QListWidgetItem *item)
{
    // 从 item 中取出保存的 QBluetoothDeviceInfo
    QBluetoothDeviceInfo info = item->data(Qt::UserRole).value<QBluetoothDeviceInfo>();

    if (!info.isValid()) {
        QMessageBox::warning(this, "连接失败", "无效的设备信息");
        return;
    }

    // 建立 BLE 连接（低功耗蓝牙）
    QLowEnergyController *controller = QLowEnergyController::createCentral(info, this);

    connect(controller, &QLowEnergyController::connected, this, [=](){
        QMessageBox::information(this, "连接成功",
                                 QString("已连接到设备: %1").arg(info.name()));
        controller->discoverServices();
    });
    connect(controller, &QLowEnergyController::disconnected, this, [=](){
        QMessageBox::warning(this, "断开连接", "设备已断开");
        controller->deleteLater();
    });
    connect(controller, &QLowEnergyController::errorOccurred,
            this, [=](QLowEnergyController::Error error){
                QMessageBox::critical(this, "错误",
                                      QString("连接失败: %1").arg(error));
                controller->deleteLater();
            });

    connect(controller, &QLowEnergyController::serviceDiscovered, this, [=](const QBluetoothUuid &uuid) {
        qDebug() << "Service discovered:" << uuid.toString();
    });

    connect(controller, &QLowEnergyController::discoveryFinished, this, [=]() {
        qDebug() << "Service discovery finished!";

        QLowEnergyService *service =
            controller->createServiceObject(QBluetoothUuid("{0000fff0-0000-1000-8000-00805f9b34fb}"), this);

        if (!service) {
            qWarning() << "Service not found!";
            return;
        }

        connect(service, &QLowEnergyService::stateChanged, this, [=](QLowEnergyService::ServiceState s) {
            if (s == QLowEnergyService::RemoteServiceDiscovered) {
                qDebug() << "FFF0 service details discovered.";

                // 找到特征
                QLowEnergyCharacteristic ch = service->characteristic(QBluetoothUuid("{0000fff1-0000-1000-8000-00805f9b34fb}"));
                if (!ch.isValid()) {
                    qWarning() << "FFF1 characteristic not found!";
                    return;
                }

                // 启用 Notify
                QLowEnergyDescriptor cccd = ch.descriptor(
                    QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration));
                if (cccd.isValid()) {
                    service->writeDescriptor(cccd, QByteArray::fromHex("0100")); // 打开通知
                }

                // // 发送一条数据（举例）
                // QByteArray tx = QByteArray::fromHex("01 02 03 04");
                // service->writeCharacteristic(ch, tx, QLowEnergyService::WriteWithoutResponse);

            }
        });

        connect(service, &QLowEnergyService::characteristicChanged,
                this, [=](const QLowEnergyCharacteristic &c, const QByteArray &value) {
                    // qDebug() << "Recv from" << c.uuid().toString()
                    // << ":" << value.toHex(' ').toUpper();

                    int oldSize = cache.size();
                    cache.resize(oldSize + value.size());
                    memcpy(cache.data() + oldSize, value.constData(), value.size());

                    auto it = std::search(cache.begin(), cache.end(),
                                          header.begin(), header.end());

                    if (it != cache.end()) {
                        int index = std::distance(cache.begin(), it);

                        if(cache.size() >= 1 + IMAGE_WIDTH * IMAGE_HEIGHT + index){
                            qDebug() << "Found at index:" << index;
                            for(int i = index + 1;i < 1 + IMAGE_WIDTH * IMAGE_HEIGHT + index;i++){
                                quint8 gray = cache[i];
                                if(ui->binaryCheckBox->isChecked()){
                                    if(gray >= ui->binarySpinBox->value()){
                                        img->setPixel(x, y, qRgb(255, 255, 255));
                                    }else{
                                        img->setPixel(x, y, qRgb(0, 0, 0));
                                    }
                                }else{
                                    img->setPixel(x, y, qRgb(gray, gray, gray));
                                }
                                x += 1;
                                if(x >= IMAGE_WIDTH){
                                    x = 0;
                                    y++;
                                }
                                if(y >= IMAGE_HEIGHT){
                                    y = 0;
                                    QPixmap pix = QPixmap::fromImage(*img);
                                    if(save){
                                        img->save(QString::number(serial++) + ".jpg");
                                    }
                                    ui->imageLabel->setPixmap(pix.scaled(ui->imageLabel->size(),
                                                                    Qt::IgnoreAspectRatio,  // 不保持比例，直接拉伸填充
                                                                    Qt::SmoothTransformation)); // 平滑缩放

                                }
                            }
                            cache.erase(cache.begin(), cache.begin() + index + 1 + IMAGE_WIDTH * IMAGE_HEIGHT);
                        }
                    }
                    else{
                        cache.clear();
                    }
                });

        // 开始发现 service 内部的 characteristic
        service->discoverDetails();
    });

    controller->connectToDevice();

}

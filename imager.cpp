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
    connect(ui->detectButton, &QPushButton::clicked, this, &Imager::detectButtonClicked);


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
    if(!ui->serialCheckBox->isChecked()){
        discoveryAgent->start();
        ui->scanButton->setEnabled(false);

        QTimer::singleShot(10000, this, [this]() {
            ui->scanButton->setEnabled(true);
            discoveryAgent->stop();
        });
    }
    else{
        // 扫描串口设备
        const auto ports = QSerialPortInfo::availablePorts();
        for (const QSerialPortInfo &port : ports) {
            QString label = QString("%1 (%2)")
            .arg(port.portName(),
                 port.description().isEmpty() ? "Unknown" : port.description());
            QListWidgetItem *item = new QListWidgetItem(label, ui->deviceList);
            item->setData(Qt::UserRole, port.portName());  // 把端口名存起来，后续连接时用
        }

        if (ports.isEmpty()) {
            QListWidgetItem *item = new QListWidgetItem("未发现串口设备", ui->deviceList);
            item->setFlags(Qt::NoItemFlags); // 不可点击
        }
    }
}

void drawRedBox(QImage *img, int x1, int y1, int x2, int y2) {
    if (!img) return;

    QPainter painter(img);
    painter.setPen(QPen(Qt::red, 2)); // 红色线条，宽度 2
    painter.drawRect(QRect(QPoint(x1, y1), QPoint(x2, y2)));
    painter.end();
}

void Imager::parsePythonOutput(const QString &output) {
    // 1. 去掉首尾空白符和换行
    QString jsonStr = output.trimmed();

    // 2. 如果字符串带双引号包裹（Python 输出可能是 "[{...}]"）
    if (jsonStr.startsWith("\"") && jsonStr.endsWith("\"")) {
        jsonStr = jsonStr.mid(1, jsonStr.length() - 2);  // 去掉首尾引号
        jsonStr.replace("\\\"", "\"");                    // 转义反斜杠
    }

    // 3. 解析 JSON
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8(), &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "JSON 解析错误:" << parseError.errorString();
        return;
    }

    if (!doc.isArray()) {
        qWarning() << "JSON 不是数组类型!";
        return;
    }

    QJsonArray arr = doc.array();
    for (const QJsonValue &val : arr) {
        QJsonObject obj = val.toObject();
        int x1 = obj["x1"].toInt();
        int y1 = obj["y1"].toInt();
        int x2 = obj["x2"].toInt();
        int y2 = obj["y2"].toInt();
        double score = obj["score"].toDouble();
        int cls = obj["class"].toInt();
        if(score > 0.1){
            qDebug() << "x1:" << x1 << "y1:" << y1
                     << "x2:" << x2 << "y2:" << y2
                     << "score:" << score << "class:" << cls;


            drawRedBox(img, x1, y1, x2, y2);

            QPixmap pix = QPixmap::fromImage(*img);
            ui->imageLabel->setPixmap(pix.scaled(ui->imageLabel->size(),
                                                 Qt::IgnoreAspectRatio,  // 不保持比例，直接拉伸填充
                                                 Qt::SmoothTransformation)); // 平滑缩放

            switch(cls){
            case 0:
                ui->outputLabel->setText("大雾");
                break;
            case 1:
                ui->outputLabel->setText("火灾");
                break;
            case 2:
                ui->outputLabel->setText("台风");
                break;
            }

            quint8 byteToSend = cls;  // 需要发送的字节

            if(serialPort){
                serialPort->write(reinterpret_cast<const char*>(&byteToSend), 1);
            }
        }

    }


}


void Imager::detectButtonClicked(){
    img->save("input.jpg");

    QFileInfo fileInfo("input.jpg");
    QString absolutePath = fileInfo.absoluteFilePath();

    QProcess process;

    // Conda 环境里的 Python
    QString pythonExe = "D:\\ProgramData\\anaconda3\\envs\\onnx\\python.exe";

    // Python 脚本路径
    QString script = "D:\\onnx\\onnx.py";

    QStringList args;
    args << script << absolutePath;

    process.start(pythonExe, args);
    if (!process.waitForFinished(10000)) {
        qWarning() << "Python 脚本超时或失败!";
        return;
    }

    QString output = process.readAllStandardOutput();
    QString error = process.readAllStandardError();
    if (!error.isEmpty()) qWarning() << "Python 错误:" << error;

    qDebug() << "Python 输出:" << output;

    parsePythonOutput(output);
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
    QVariant data = item->data(Qt::UserRole);

    // 如果是串口：data 里存的是 QString
    if (data.canConvert<QString>()) {
        QString portName = data.toString();
        serialPort = new QSerialPort(portName, this);

        serialPort->setBaudRate(QSerialPort::Baud115200);
        serialPort->setDataBits(QSerialPort::Data8);
        serialPort->setParity(QSerialPort::NoParity);
        serialPort->setStopBits(QSerialPort::OneStop);
        serialPort->setFlowControl(QSerialPort::NoFlowControl);

        if (!serialPort->open(QIODevice::ReadWrite)) {
            QMessageBox::critical(this, "串口错误",
                                  QString("无法打开串口 %1: %2")
                                      .arg(portName, serialPort->errorString()));
            serialPort->deleteLater();
            return;
        }

        QMessageBox::information(this, "串口连接成功",
                                 QString("已连接到串口: %1").arg(portName));

        connect(serialPort, &QSerialPort::readyRead, this, [=]() {
            QByteArray value = serialPort->readAll();

            int oldSize = cache.size();
            cache.resize(oldSize + value.size());
            memcpy(cache.data() + oldSize, value.constData(), value.size());

            auto it = std::search(cache.begin(), cache.end(),
                                  header.begin(), header.end());

            if (it != cache.end()) {
                int index = std::distance(cache.begin(), it);

                if(cache.size() >= header.size() + IMAGE_WIDTH * IMAGE_HEIGHT + index){
                    qDebug() << "Found image at index:" << index;
                    for(int i = index + header.size(); i < header.size() + IMAGE_WIDTH * IMAGE_HEIGHT + index; i++){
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
                                                                 Qt::IgnoreAspectRatio,
                                                                 Qt::SmoothTransformation));
                        }
                    }
                    cache.erase(cache.begin(), cache.begin() + index + header.size() + IMAGE_WIDTH * IMAGE_HEIGHT);
                }
            }
            else{
                cache.clear();
            }
        });

        return; // 串口路径结束
    }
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



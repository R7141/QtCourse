#ifndef PLANCARE_IRRIGATION_PUBLISHER_H
#define PLANCARE_IRRIGATION_PUBLISHER_H

#include <QByteArray>
#include <QObject>
#include <QString>

namespace PlantCare {

class MqttClient;

// Abstract publish seam for the irrigation control service. The production
// implementation forwards to MqttClient (QoS 1, no retain); unit tests inject
// a fake to exercise publish success/failure without a broker.
class IrrigationCommandPublisher : public QObject
{
    Q_OBJECT
public:
    explicit IrrigationCommandPublisher(QObject *parent = nullptr)
        : QObject(parent) {}
    ~IrrigationCommandPublisher() override = default;

    virtual bool isConnected() const = 0;
    // Returns the MQTT publish id (>0) on success, or -1 when the command
    // could not be handed to the MQTT client.
    virtual qint32 publishCommand(const QString &topic, const QByteArray &payload,
                                  quint8 qos) = 0;
};

// Production publisher forwarding downlink irrigation commands to MqttClient.
class MqttIrrigationPublisher : public IrrigationCommandPublisher
{
    Q_OBJECT
public:
    explicit MqttIrrigationPublisher(MqttClient *client, QObject *parent = nullptr);

    bool isConnected() const override;
    qint32 publishCommand(const QString &topic, const QByteArray &payload,
                          quint8 qos) override;

private:
    MqttClient *m_client = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_IRRIGATION_PUBLISHER_H

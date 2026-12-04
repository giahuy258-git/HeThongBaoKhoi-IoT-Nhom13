import json
import paho.mqtt.publish as publish

telemetry = {
    "smoke_ppm": 215,
    "temperature": 29.5,
    "humidity": 65.0,
    "fan_state": "OFF",
    "buzzer_state": "OFF",
    "mode": "AUTO",
    "alarm_state": "NORMAL",
    "smoke_th": 400,
    "temp_th": 55.0,
    "output_mask": 20,
    "mask_hex": "0x14"
}

publish.single(
    "iot/n13_baokhoi/telemetry",
    payload=json.dumps(telemetry),
    hostname="broker.hivemq.com",
    port=1883
)
print("Telemetry with 74HC595 published successfully!")

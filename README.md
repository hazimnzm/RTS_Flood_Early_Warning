# RTS_Flood_Early_Warning

## AT01 sensor acquisition

AT01 samples the potentiometer on GPIO 0 every 100 ms using the ESP32-C3's
12-bit ADC. ADC values from 0 through 4095 map linearly to 0 through 3000 mm
(0-300 cm); out-of-range ADC values are marked invalid and recorded as sensor
faults. Each sample uses the shared `SensorReading` format (`sampleId`,
`sampledAtUs`, `levelMm`, `valid`) and is published with
`SharedSensorData::push()` for AT02. AT01's timing and fault records use the
same logger queue as the other tasks.
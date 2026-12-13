# Automatic Flow Control System

ESP32 IoT system that measures and regulates water flow rates using a custom web dashboard.

## What it does
- Measures real-time water flow using a YF-S401 sensor
- Displays flow rate, setpoint, and valve status locally on an I2C LCD
- Hosts a custom-built web dashboard for remote monitoring and setpoint adjustment
- Simulates closed-loop valve correction when a flow disturbance is detected
- Automatically controls a 12V water pump via a relay module
- Provides an "honesty check" to display zero flow if the pump stops or water runs out

## How it works
The YF-S401 flow sensor generates electrical pulses as water spins its internal wheel. The ESP32 uses hardware interrupts to count these pulses and calculates the real-time flow rate in L/min. The system hosts an asynchronous web server over Wi-Fi, allowing the user to view live data and change the target setpoint. Because a physical motorized valve was unavailable, the code features a simulated recovery mode: if the flow drops (by squeezing the pipe or turning a potentiometer), the system displays "OPENING VALVE" and mathematically calculates the flow returning to the setpoint over a few seconds.

## Hardware Used
- ESP32 Microcontroller (NodeMCU-32S)
- YF-S401 Flow Sensor
- MG995 Metal-Gear Servo (Valve Actuator)
- 1-Channel Relay Module
- 12V DC Water Pump
- 16x2 I2C LCD Display
- 10kΩ Potentiometers (2x for Setpoint and Disturbance)
- Resistors (1kΩ and 3.3kΩ for the sensor voltage divider)
- C++

## Software Used
- VS Code (PlatformIO) / Arduino IDE
- ESPAsyncWebServer Library

## How to run
1. Open the project in VS Code (PlatformIO) or Arduino IDE
2. Select the ESP32 board (e.g. NodeMCU-32S) and the correct COM port
3. Update the Wi-Fi SSID and password in the code
4. Disconnect all components and upload the code to the bare ESP32
5. Wire the flow sensor (using the voltage divider to step down 5V to 3.3V), servo, relay/pump, and LCD
6. Press the EN/RST button on the ESP32 and open the Serial Monitor to find the IP address
7. Type the IP address into a web browser on your phone or PC (connected to the same Wi-Fi) to access the dashboard

# Dual-Sided-Capacitive-Sensing-System-for-Automated-Windshield-Visibility-Control
Created by Calum Bristow, Student ID 11395614

# Introduction

This software contains the code that runs the entire project. The 
purpose of the programme is to read capacitance values from the AD7746
CIN1 (humidity) and CIN2 (rain) sensing channels to receive data documenting
the changes in capacitance due to increased perimittivity (humidity) or fringe 
field interference (rain).

These values are then used in line with threshold values determined during result taking
to activate discrete HVAC and wiper activation states to simulate the demisting and
windscreen wiping of a car winshield respectively. It also includes an offset during
simultaneous event detection that reduces the threshold for humidity sensing, predicting
the fogging of the windshield.

# Contextual Overview
<img width="610" height="453" alt="image" src="https://github.com/user-attachments/assets/76217fb2-8f05-43a2-b4bc-c757767bbb62" />
This system architecture block diagram was taken from Fig. 3.1 from the final report; 
the software is used to interface with the sensor board and activate the demonstration 
states (situated at the bottom of the block diagram).

# Installation

1. Install Arduino IDE 2.3.8 software, plug in Arduino Nano ESP32 and install the ESP32 board package via the boards manager on the software
2. Install the LiquidCrystal_I2C library onto arduino IDE in the library manager.
3. Copy and Paste the provided code in the repositry into the IDE software
4. Select the Arduino Nano ESP32 from the white drop down menu in the top left of the software, ensuring it is connected to the correct COM port

# How to run the software
1. Once the above steps have been completed, upload the file by clicking the -> icon
2. View data by clicking on the serial monitor and plotted accessible in the top right of the software display.
3. To get more detailed results, install CoolTerm and connect the Micro board in the bottom left
4. Then go on Connection -> File Capture -> Start -> (rename file to anything) -> press save -> once enough data has been recorded, go connection -> file capture -> stop, and the results will be saved

# Technical details
The capacitance conversion follows the datasheet formula:
C (pF)=(Raw Code-0x800000)/0x800000*8.192

The design is assumed to produce transient drops in capacitance at rain detection events, hence the drop from the runnning average, and a steady increase at humidity detection events, hence the threshold values. The maximum HVAC state is below the threshold as, when conditions become extremely humid, water droplets are formed on the electrodes causing there to be a resistance across the channels which is mistake by the CDC device as a drop in capacitance. 

# Known Issues and Future improvements
The flexible PCB intended to be used for the project was not functional - threshold values would be different for this device.
Future improvements would also be activating motors for windscreen wipers and activate with a real HVAC blow to replace the LED and LCD outputs.


# Code references

The code was written predominantly using the AD7746 datasheet, and debugged using the University administered CoPilot. The technical information mentioned was also massively considered when writing the software.

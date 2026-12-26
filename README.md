# Lexa – AI-Powered Voice & Vision-Based Robot Car

An AI-powered robotic vehicle integrating voice commands, camera-based interaction, obstacle detection, and conversational AI using ESP32, Python, and OpenAI APIs.

<p align="center">
  <img src="media/robot-car.jpeg" alt="Lexa Robot Car Prototype" width="75%">
</p>

<p align="center">
  <b>AI • Robotics • IoT • Embedded Systems • Computer Vision</b>
</p>

---

## 📌 Project Overview

**Lexa** is an AI-powered robot car developed as an academic robotics project. It combines embedded systems, wireless communication, voice interaction, and AI-based capabilities to create an interactive robotic vehicle.

The system uses ESP32 microcontrollers to control hardware components and communicate with a Python backend over Wi-Fi. The backend integrates OpenAI services for speech processing, conversational responses, and audio generation.

The project explores how artificial intelligence and embedded hardware can work together to create a voice-interactive robotic system.

## 🎯 Project Objectives

- Develop a robotic vehicle capable of responding to voice commands.
- Integrate AI-powered conversational interaction.
- Implement wireless communication between the robot and a Python backend.
- Integrate camera functionality for visual interaction.
- Implement obstacle detection using an ultrasonic sensor.
- Explore the integration of embedded systems, robotics, and AI.

## ✨ Key Features

- **Voice-Controlled Movement:** Supports commands such as forward, backward, left, right, and stop through the Python command-processing logic.
- **AI Conversational Interaction:** Uses OpenAI's language model API to generate conversational responses.
- **Speech Processing:** Integrates speech transcription and text-to-speech API calls.
- **Camera Functionality:** Uses an ESP32-CAM module for image capture and HTTP camera streaming.
- **Obstacle Detection:** Uses an HC-SR04 ultrasonic sensor in the hardware design.
- **Wireless Communication:** Uses Wi-Fi, UDP-based server discovery, and WebSocket communication.
- **Audio Feedback:** Uses a microphone, amplifier, and speaker system for voice interaction.

*Note: Features listed describe the project's design and implementation. The repository preserves an earlier academic prototype; not every feature has been independently re-tested against the current source code.*

## 🛠️ Hardware Components

| Component | Purpose |
|---|---|
| ESP32-CAM (AI Thinker) | Camera functionality and motor-control communication |
| ESP32 DevKit | Audio and peripheral control |
| INMP441 Microphone | Audio input |
| MAX98357A Amplifier | Audio amplification |
| Speaker | Voice output |
| HC-SR04 Ultrasonic Sensor | Distance measurement and obstacle detection |
| L298N Motor Driver | DC motor control |
| DC Motors | Robot movement |
| Battery | Power supply |
| Buck Converter | Voltage regulation |
| Robot Chassis and Wheels | Physical vehicle structure |

## 💻 Software and Technologies

- **Programming Languages:** Python, C++ (Arduino)
- **Embedded Platform:** ESP32
- **Backend:** Flask
- **Communication:** Wi-Fi, UDP, WebSockets
- **AI Integration:** OpenAI API
- **Audio Processing:** Speech-to-text and text-to-speech API integration
- **Development Environment:** Arduino IDE and Python

## 🏗️ System Architecture

The project follows a distributed architecture in which embedded hardware communicates with a Python backend.

1. The ESP32-CAM connects to the Wi-Fi network.
2. The Python backend provides server functionality.
3. UDP discovery is designed to identify the Python server.
4. The ESP32-CAM establishes a WebSocket connection with the backend.
5. Audio input is uploaded to the Python backend.
6. The backend processes voice commands and generates responses.
7. Motor commands are transmitted to the ESP32-CAM.
8. Camera capture and streaming functionality are handled by the ESP32-CAM.

### System Block Diagram

![Lexa System Block Diagram](docs/Lexa Colored System Block Diagram.png)

### System Flowchart

![Lexa System Flowchart](docs/Lexa System Flowchart (UML)(1).png)

### Circuit Diagram

![Lexa Circuit Diagram](docs/Circuit-Diagram.png)

## 🔄 Working Methodology

### 1. Voice Input
The INMP441 microphone captures audio input through the audio hardware subsystem.

### 2. Audio Processing
Audio data is transmitted to the Python backend, where the transcription API is used to convert audio into text.

### 3. Command Processing
The Python backend identifies supported movement commands or sends general text prompts to the conversational AI API.

### 4. Motor Control
The backend sends JSON commands over WebSocket communication. The ESP32-CAM processes the commands and controls the motor driver.

### 5. Camera Interaction
The ESP32-CAM supports image capture and an HTTP camera stream. A capture request can also be sent through the WebSocket connection.

### 6. Audio Response
The backend generates speech using text-to-speech functionality and sends playback instructions to the ESP32 DevKit.

## 📂 Repository Structure

```text
Lexa-AI-Robot-Car/
│
├── docs/
│   ├── Project-Synopsis.pdf
│   ├── Research-Paper.pdf
│   ├── Block-Diagram.png
│   ├── System-Flowchart.png
│   └── Circuit-Diagram.png
│
├── firmware/
│   ├── ESP32-CAM/
│   │   └── FINAL_ESP32_CAM.ino
│   │
│   └── ESP32-DevKit/
│       └── ESP32_DevKit.ino
│
├── software/
│   └── python-client/
│       ├── esp32_client_ai.py
│       └── requirements.txt
│
├── media/
│   ├── images/
│   │   ├── lexa-prototype.jpg
│   │   ├── robot-front.jpg
│   │   └── hardware-assembly.jpg
│   │
│   └── videos/
│       └── robot-demonstration.mp4
│
├── .gitignore
├── LICENSE
├── CONTRIBUTING.md
└── README.md
```


## ⚙️ Setup and Installation

### Prerequisites

- Python installed on your computer.
- Arduino IDE.
- ESP32 board support package.
- Required ESP32 Arduino libraries.
- OpenAI API key.
- ESP32 hardware and supporting electronic components.

### 1. Clone the Repository

```bash
git clone https://github.com/vaibhavyadav2006/Lexa-AI-Robot-Car.git
cd Lexa-AI-Robot-Car
```

### 2. Install Python Dependencies

```bash
cd software/python-client
pip install -r requirements.txt
```

### 3. Configure OpenAI API Key

Set your API key as an environment variable.

Windows PowerShell:

```powershell
$env:OPENAI_API_KEY="your_api_key"
```

Linux/macOS:

```bash
export OPENAI_API_KEY="your_api_key"
```

The Python source must initialize the OpenAI client using this environment variable.

### 4. Configure ESP32

- Open the ESP32-CAM firmware in Arduino IDE.
- Select the appropriate ESP32 board.
- Configure Wi-Fi credentials securely.
- Install the required Arduino libraries.
- Upload the firmware to the ESP32-CAM.

### 5. Run the Python Backend

```bash
python esp32_client_ai.py
```

*The setup instructions describe the intended workflow. The archived source code may require configuration and compatibility fixes before it runs successfully.*


## 📄 Project Documentation

The following documents provide additional information about the project:
- [Research Paper](docs/Research-Paper.pdf)

## 👨‍💻 Team and Contributions

This project was developed as a collaborative academic robotics project.

**Team Leader:** Vaibhav Yadav

My involvement included project coordination, hardware and software integration, and development of the AI-powered robotics system.

The project brought together embedded programming, wireless communication, audio processing, and AI integration.

## 🚀 Future Scope

- Improve real-time object detection and image understanding.
- Implement more reliable autonomous navigation.
- Improve obstacle avoidance and distance-based movement.
- Add advanced voice-command recognition.
- Improve hardware integration and power management.
- Develop a more robust and modular software architecture.

## ⚠️ Project Status

This repository documents an earlier academic prototype.

Development is currently inactive. The code and documentation are preserved for educational purposes and as a record of the project's development.

Some components may require updates, configuration changes, or additional testing before reuse.

## 📜 License

This project is distributed under the MIT License. See [LICENSE](LICENSE) for details.

---

**Built with curiosity, creativity, and a passion for robotics and artificial intelligence.**

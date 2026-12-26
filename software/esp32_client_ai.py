import uuid
import threading
import socket
from flask import Flask, request, send_file, jsonify
from flask_cors import CORS
from flask_sock import Sock
from openai import OpenAI

client = OpenAI(api_key="")

app = Flask(__name__)
CORS(app)
sock = Sock(app)

# WebSocket clients
ws_cam = None
ws_audio = None



DISCOVERY_PORT = 37020
DISCOVERY_SIGNATURE = "ESP32_DISCOVER_ACK"

def auto_discovery_server():
    sockd = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sockd.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sockd.bind(("", DISCOVERY_PORT))
    print(f"🔍 Auto-discovery running on UDP {DISCOVERY_PORT}")

    while True:
        try:
            data, addr = sockd.recvfrom(1024)
            msg = data.decode().strip()

            if msg == "ESP32_DISCOVER":
                server_ip = addr[0]
                response = f"{DISCOVERY_SIGNATURE}:{server_ip}:8000"
                sockd.sendto(response.encode(), addr)
                print(f"Discovery → Reply to {addr[0]}")
        except Exception as e:
            print("Discovery error:", e)


threading.Thread(target=auto_discovery_server, daemon=True).start()



@app.route('/upload_audio', methods=['POST'])#audio upload
def upload_audio():
    raw = request.data
    filename = f"audio_{uuid.uuid4()}.wav"

    with open(filename, "wb") as f:
        f.write(raw)

    print("Received audio:", filename)
    text = transcribe_audio(filename)
    print("Transcribed:", text)

    
    handle_voice_command(text)

    return jsonify({"status": "ok", "text": text})




def transcribe_audio(filepath):#api wishper
    audio_file = open(filepath, "rb")

    result = client.audio.transcriptions.create(
        model="gpt-4o-mini-tts",
        file=audio_file
    )

    return result.text




def handle_voice_command(text):
    global ws_cam

    t = text.lower()

    if "forward" in t:
        send_cmd_to_cam({"type":"motor","action":"forward","speed":180})
        speak("Moving forward")

    elif "back" in t:
        send_cmd_to_cam({"type":"motor","action":"back","speed":180})
        speak("Reversing")

    elif "left" in t:
        send_cmd_to_cam({"type":"motor","action":"left","speed":180})
        speak("Turning left")

    elif "right" in t:
        send_cmd_to_cam({"type":"motor","action":"right","speed":180})
        speak("Turning right")

    elif "stop" in t:
        send_cmd_to_cam({"type":"motor","action":"stop"})
        speak("Stopping now")

    elif "take picture" in t or "capture" in t:
        speak("Capturing image")
        analyze_camera_frame()

    else:
        # Send to ChatGPT directly
        reply = ask_chatgpt(text)
        speak(reply)




def ask_chatgpt(prompt): #text model
    r = client.chat.completions.create(
        model="gpt-4.1",
        messages=[{"role":"user","content":prompt}]
    )
    return r.choices[0].message.content



def analyze_camera_frame():#vision api
    global ws_cam

    if ws_cam:
        ws_cam.send('{"type":"camera","cmd":"capture"}')




def synthesize_tts(text):#tts 
    output_name = f"tts_{uuid.uuid4()}.wav"

    response = client.audio.speech.create(
        model="gpt-4o-mini-tts",
        voice="alloy",
        input=text
    )

    with open(output_name, "wb") as f:
        f.write(response.read())

    return output_name


@app.route("/get_tts/<fname>")
def get_tts(fname):
    return send_file(fname)



def speak(text): #tell dev kit to play audio
    global ws_audio

    f = synthesize_tts(text)
    if ws_audio:
        ws_audio.send(f'{{"type":"play_tts","file":"{f}"}}')



@sock.route('/ws_cam') #websocket
def ws_cam_handler(ws):
    global ws_cam
    ws_cam = ws
    print("ESP32-CAM connected")

    while True:
        msg = ws.receive()
        print("CAM:", msg)


@sock.route('/ws_audio')
def ws_audio_handler(ws):
    global ws_audio
    ws_audio = ws
    print("DevKit connected")

    while True:
        msg = ws.receive()
        print("AUDIO:", msg)



if __name__ == "__main__":
    app.run(host="0.0.0.0", port=8000)
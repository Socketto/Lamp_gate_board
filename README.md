This board, designed with an ESP8266 and programmed in Arduino, is capable of reading a 12V input and sending an MQTT message with the input status.  
  
![Board1](images/board0.jpg)  
  
It was used to remotely check the status of the gate light, which was not connected to any indicator inside the house. Without an indoor indicator for the open gate, it was impossible to determine its status and automate the garden lights and other functions. 
  
![Board2](images/board1.jpg)  
  
However, thanks to this board, it is now possible to implement automation when the gate is opened or closed.  
  
![Board3](images/board2.jpg)  
  
## Initial configuration  
  
1. Compile and upload the `arduino/Gate/Gate.ino` sketch to the ESP8266. The `.bin` file in the repository is not automatically updated when the sketch changes: rebuild it before use.  
![Board4](images/board3.jpg)  
2. If no valid configuration exists, the board creates the open network `Gate-Setup-<id>`. Connect to it and open `http://192.168.4.1/` (the network name and address are also shown on the serial monitor at 115200 baud).
3. Enter the Wi-Fi SSID and password, MQTT server and credentials, and OTA username and password. The Wi-Fi password can be empty for an open network; MQTT credentials can be empty if the broker does not require authentication. The MQTT port remains 1883.
4. For DHCP, leave all static IP fields empty; otherwise, specify the IP address, gateway and subnet mask. Save the settings: the board stores them in flash-emulated EEPROM and restarts.
  
If the initial Wi-Fi connection fails within 10 minutes of startup, the board opens the configuration network again; all settings must be entered again. To change the configuration, restart the board while Wi-Fi is unavailable and wait for the network to open. After the configuration network has been active for 10 minutes, the board restarts as soon as no devices are connected to it, then retries the saved Wi-Fi configuration. If no valid configuration is saved, it opens the configuration network again. A connected device keeps the network active even after 10 minutes, until it disconnects or the settings are saved. A Wi-Fi interruption after a successful connection does not start the configuration network.
  
**Security:** the configuration network is open and the page uses HTTP: anyone nearby can intercept or modify the credentials. Configure the board only in a trusted environment. Settings are stored in plaintext in flash; the OTA page also uses HTTP and does not encrypt credentials or firmware. The OTA username protects the web page; ArduinoOTA uses only the OTA password.
  
 
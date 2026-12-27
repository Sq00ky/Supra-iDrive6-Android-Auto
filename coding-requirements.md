# This file contains a list of coding requirements needed for Android Auto to work properly
These can be coded in using BimmerCode, BimmerUtility, esys, ProTool, or any other BMW Coding Apps
## HMI Plugin
**3000 HMI:**

REMOTE_HMI -> AKTIV

A4A -> AKTIV

A4A_REMOTE_APS -> AKTIV

## Bluetooth / ServiceRequestError
Before changing any coding, check two things in iDrive -> Mobile devices -> (the phone):
1. **Audio** is ticked. While the phone has no Bluetooth audio (A2DP) link to the car, the car refuses Android Auto's
   Bluetooth link however the car is coded. nbt-aad v1.9.132+ says so: the iDrive row reads "Car refused phone: turn on
   Bluetooth audio (Audio)", and the log prints the phone's service list and an `A2DP_SOURCE(0)` line (#480).
2. **Apps** is unticked. The BMW/MINI companion app (My BMW) can hold the Bluetooth serial link Android Auto needs
   (#463); untick Apps and pair again.

**3002 AUDIO_TUNER_TRAFFIC:**

A4A_ANDROID -> AKTIV

**3003 TELEFON_TELEMATIK_ONLINE:**

A4A_WIRELESS_ANDROID  -> AKTIV


## WiFi Direct
**3000 HMI:**

ENT_MIRACAST -> aktiv 

ENT_MC_WLAN_STREAM_DMP -> aktiv 

ENT_MIRACAST_DISPLAY_SETTINGS > aktiv 

WLAN_WIFI_DIRECT -> aktiv 

WLAN_STATUS -> aktiv

WLAN_AP -> aktiv

After that, go to Manage Mobile Devices -> Settings and make sure Vehicle WiFi is ticked

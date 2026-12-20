# Security

[← Back to the overview](../README.md)

- **Switch on the login** (tab **Authentication**) and set your own password. Without it, every device in your network
  can change the settings and upload a firmware. The default login is admin:admin.
- The login is HTTP Basic Auth **without encryption**. It protects against casual access in your network, not against
  someone who can read the network traffic.
- **Requests from other web sites are blocked** (403): a web page in your browser cannot change the camera. Exceptions are
  the stream and the last photo. See [Web API](api.md#requests-from-other-web-sites).
- The Prusa Connect token is shown only masked (the first 2 characters). Passwords (Wi-Fi, login, PrusaLink) and the
  relay data of the live video are never shown or logged.
- The service AP has the fixed password `12345678`. It switches off after the camera has connected to your Wi-Fi
  (see [Service AP](setup.md#service_ap)).
- **Firmware files are not signed:** anybody with access to the web page can upload a firmware.
- The live video checks the length of every network packet before it reads it (fixes in the WebRTC library, see
  the [changelog](../ESP32_PrusaConnectCam/CHANGELOG.md)).

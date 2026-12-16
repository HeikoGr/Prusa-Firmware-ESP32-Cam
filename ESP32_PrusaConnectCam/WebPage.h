/**
   @file WebPage.h

   @brief Here is saved root WEB page

   @author Miroslav Pivovarsky
   Contact: miroslav.pivovarsky@gmail.com

   https://codebeautify.org/remove-extra-spaces

   @bug: no know bug
*/

#pragma once

#define MSG_REBOOT_MCU        "Reboot process started, wait several seconds for mcu to boot up. You can close this window now"
#define MSG_SAVE_OK_REBOOT    "Save OK. Please reboot MCU"            ///< WEB app msg save OK
#define MSG_SAVE_OK_WIFI      "Save OK. Connecting to Wi-Fi. Please wait several second"
#define MSG_SAVE_OK           "Save cfg OK"                           ///< WEB app msg save OK
#define MSG_SAVE_NOTOK        "Save cfg NOT OK!"                      ///< WEB app msg save NOT OK
#define MSG_SCANNING          "Scanning Wi-Fi networks. Wait 8s..."   ///< WEB app msg Scanning wifi
#define MSG_WIFI_EAP_NOT_CFG  "Wi-Fi Enterprise not enabled. Save the Wi-Fi network name (SSID), username and password first"
#define MSG_UPDATE_START      "Start updating"

/* ------------------------------------------------------------------------------------------------------------ */
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="en">
<head>
	<meta charset="utf-8">
	<meta name="viewport" content="width=device-width, initial-scale=1">
	<title>Prusa ESP32-cam</title>
	<link rel="icon" href="/favicon.svg" type="image/svg+xml">
	<link rel="stylesheet" type="text/css" href="styles.css">
	<script src="/jquery-3.7.0.min.js"></script>
	<script src="scripts.js"></script>
</head>
<body>
	<header>
		<img src="esp32_cam.svg" id="logo" alt="Prusa Connect ESP32 cam">
		<nav class="top_bar">
			<a href="https://forum.prusa3d.com/forum/prusa-connect-prusalink" target="_blank" rel="noopener">Forum</a>
			<a href="https://help.prusa3d.com/guide/esp-camera-for-prusa-connect_390199" target="_blank" rel="noopener">Help</a>
		</nav>
		<div class="top_bar">
			<button class="top_btn" onclick="toggleLight()"><img id="light_icon" src="light-off-icon.svg" alt=""> Light</button>
			<button class="top_btn" onclick="reboot()"><img src="reboot-icon.svg" alt=""> Reboot</button>
		</div>
	</header>
	<div id="offline" class="notice error" hidden>Camera is not reachable. Trying again...</div>
	<main>
		<section id="view">
			<div id="viewer">
				<img id="photo" alt="Last photo from the camera" title="Click to enlarge" onclick="openImage()" hidden>
				<div id="photo_empty">Waiting for the first photo...</div>
				<span id="live_badge" hidden>LIVE</span>
			</div>
			<p id="photo_info">&nbsp;</p>
			<div id="player" hidden>
				<button class="btn" id="tl_pause" onclick="tlPause(!tl.paused)">Pause</button>
				<input type="range" class="slider" id="tl_pos" min="0" max="0" value="0" aria-label="Frame of the timelapse" oninput="tlSeek(+this.value)">
				<button class="btn" onclick="tlClose()">Close</button>
			</div>
			<div id="view_note" class="notice" hidden></div>
			<div class="btn_row">
				<button class="btn primary" id="live_btn" onclick="setLive(!live)">Start live view</button>
				<button class="btn" id="capture_btn" onclick="requestPhoto(0)">Take photo</button>
				<button class="btn" id="send_btn" onclick="sendPhoto()">Send to Prusa Connect</button>
				<button class="btn" id="download_btn" onclick="downloadPhoto()" disabled>Download photo</button>
			</div>
			<p class="hint">A photo is taken every <b><span id="refreshInterval">-</span> s</b>. Last upload: <b id="upload_status">-</b></p>
		</section>
		<section id="side">
			<nav id="links">
				<a href="#control">Control</a>
				<a href="#timelapse">Timelapse</a>
				<a href="#camera">Camera</a>
				<a href="#wifi">Wi-Fi</a>
				<a href="#auth">Authentication</a>
				<a href="#system">System</a>
				<a href="#temperature">Temperature</a>
			</nav>
			<div id="panel_control" class="panel" hidden>
				<h2>Focus</h2>
				<p id="af_none" hidden>This camera has a fixed focus. Autofocus needs an OV5640 module with autofocus.</p>
				<div id="af_controls">
					<p>Status: <b id="af_status">-</b></p>
					<div class="btn_row">
						<button class="btn" onclick="afButton('/af_single')">Focus now</button>
						<button class="btn" onclick="afButton('/af_continuous')">Continuous focus</button>
						<button class="btn" onclick="afButton('/af_pause')">Hold focus</button>
						<button class="btn" onclick="afButton('/af_release')">Release lens</button>
					</div>
					<p class="hint">To test the autofocus, press <b>Release lens</b> (the image gets blurry), then <b>Focus now</b> (it gets sharp again).</p>
				</div>
				<h2>Zoom</h2>
				<div class="range_row"><input type="range" class="slider" min="100" max="400" step="10" value="100" id="zoomid" aria-label="Digital zoom" onchange="setZoom(this.value)"> <b id="zoom_val">1.0x</b></div>
				<p class="hint">Digital zoom. The maximum depends on the resolution.</p>
				<div id="pt_box">
					<h2>Position</h2>
					<div id="pt_frame"><div id="pt_crop"></div></div>
					<p class="hint" id="pt_hint">Zoom in first, then drag the frame to choose the visible part.</p>
				</div>
			</div>
			<div id="panel_timelapse" class="panel" hidden>
				<h2>Timelapse video</h2>
				<p>Status: <b id="tl_status">-</b></p>
				<div class="btn_row">
					<button class="btn primary" id="tl_show" onclick="tlOpen()" disabled>Show recording so far</button>
					<button class="btn" id="tl_btn" onclick="tlVideo()">Start recording</button>
					<a class="btn" href="/sd_files">Files on the SD card</a>
				</div>
				<table class="cfg">
					<tr><td title="Starts the recording when the printer starts to print, and stops it at the end of the print.">Record every print</td><td><label class="switch"><input type="checkbox" id="pl_autoid" onchange="plAuto(this.checked)"><span class="checkbox_slider"></span></label></td></tr>
					<tr><td title="Save each photo also to the microSD card.">Save each photo to the SD card</td><td><label class="switch"><input type="checkbox" id="timelapsid" onchange="savePhotos(this.checked)"><span class="checkbox_slider"></span></label></td></tr>
				</table>
				<h2>Printer (PrusaLink)</h2>
				<p>Status: <b id="pl_status">-</b></p>
				<table class="cfg">
					<tr><td>IP address</td><td><input type="text" id="pl_ip"></td></tr>
					<tr><td>API key</td><td><input type="password" id="pl_key" placeholder="(saved)" autocomplete="off"></td></tr>
					<tr><td></td><td><button class="btn" onclick="plSave()">Save</button></td></tr>
				</table>
				<p class="hint">The connection is needed for <b>Record every print</b>.</p>
			</div>
			<div id="content" class="panel" hidden></div>
		</section>
	</main>
	<footer>
		<span>Prusa Connect ESP32 cam</span>
		<span>Author Miroslav Pivovarsky</span>
		<span><a href="#license">Licence</a> <a href="#gtac">General Terms and Conditions</a> <a href="#privacypolicy">Privacy Policy</a> <a href="#cookie">Cookie Preferences</a></span>
		<a href="https://github.com/Prusa-Development/Prusa-Firmware-ESP32-Cam/" target="_blank" rel="noopener"><img src="github-icon.svg" alt="GitHub"></a>
	</footer>
	<div id="toast" role="status" aria-live="polite"></div>
</body>
</html>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char page_auth_html[] PROGMEM = R"rawliteral(
	
		<table class="cfg">
			<tr><th colspan="2">Set web authentication</th></tr>
			<tr><td>Web authentication </td><td><label class="switch"><input type="checkbox" name="basicauth_enable" id="authid" onchange="changeValue(this.checked, 'basicauth_cfg?basicauth_enable=', 'auth')"><span class="checkbox_slider"></span></label> <span id="status_auth"></span></td></tr>
			<tr><td>Username </td><td><input type="text" name="auth_username" id="auth_username"></td></tr>
			<tr><td>Password </td><td class="password"><input type="password" name="auth_password" id="auth_password"><span class="toggle-password" onclick="togglePasswordVisibility()"><img id="eye-icon" src="eye.svg" alt="Show Password"></span></td></tr>
			<tr><td>Confirm Password </td><td class="password"><input type="password" name="auth_password_confirm" id="auth_password_confirm"><span class="toggle-password" onclick="togglePasswordVisibility()"><img id="eye-icon-confirm" src="eye.svg" alt="Show Password"></span><span id="pass_match"></span></td></tr>
			<tr><td></td><td><button class="btn btn_save_a" onclick="setAuth( document.getElementById('auth_username').value, document.getElementById('auth_password').value)">Save</button></td></tr>
		</table>
	
<script>
	get_data("auth");
	document.getElementById("auth_password").addEventListener("input", validatePasswords);
    document.getElementById("auth_password_confirm").addEventListener("input", validatePasswords);
    validatePasswords();
</script>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char page_wifi_html[] PROGMEM = R"rawliteral(
<table class="cfg">
	<tr><th colspan="2">Connection</th></tr>
	<tr><td>Status</td><td id="wifi_network_status"></td></tr>
	<tr><td>Network</td><td id="ssid"></td></tr>
	<tr><td>Signal</td><td><span id="main-wifi-signal"></span><span id="rssi_percentage"></span>% / <span id="rssi"></span> dBm</td></tr>
	<tr><td>IP address</td><td id="ip"></td></tr>
	<tr><td>mDNS</td><td>http://<span id="mdns"></span>.local</td></tr>
</table>
<h2>Available networks</h2>
<table id="wifi_ntw"><tr><th>Name (SSID)</th><th>Signal</th><th>Channel</th><th>Encryption</th></tr></table>
<button class="btn" onclick="scanWifi()">Scan Wi-Fi networks</button>
<table class="cfg">
	<tr><th colspan="2">Connect to a network</th></tr>
	<tr><td >Wi-Fi network name (SSID) </td><td><input type="text" name="wifi_ssid" id=wifi_ssid_id ></td></tr>
	<tr><td >Password </td><td><input type="password" name="wifi_pass" id=wifi_pass_id></td></tr>
	<tr><td></td><td><button class="btn" onclick="setWifi(document.getElementById('wifi_ssid_id').value, document.getElementById('wifi_pass_id').value)">Save & Connect</button></td></tr>
</table>
<details>
	<summary>Advanced Wi-Fi settings</summary>
	<table class="cfg">
		<tr><td>Enable service AP </td><td><label class="switch"><input type="checkbox" name="serviceap_enable" id="serviceapid" onchange="changeValue(this.checked, 'set_bool?serviceap_enable=', 'wifi')"><span class="checkbox_slider"></span></label> <span id="status_serviceap"></span></td></tr>
		<tr><td>Wi-Fi client IPv4 Method</td><td><select class="select" id="ipcfgid" name="ipcfg" onchange="changeValue(this.value, 'set_int?ipcfg=', 'wifi')"><option value="0">DHCP</option><option value="1">Manual (static IP)</option></select></td></tr>
		<tr><td>IP address</td><td><input type="text" name="net_ip" id=net_ip_id></td></tr>
		<tr><td>Subnet mask</td><td><input type="text" name="net_mask" id=net_mask_id></td></tr>
		<tr><td>Default gateway</td><td><input type="text" name="net_gw" id=net_gw_id></td></tr>
		<tr><td>DNS server</td><td><input type="text" name="net_dns" id=net_dns_id></td></tr>
		<tr><td></td><td><button class="btn" onclick="setWifiNet(document.getElementById('net_ip_id').value, document.getElementById('net_mask_id').value, document.getElementById('net_gw_id').value, document.getElementById('net_dns_id').value)">Save</button></td></tr>
		<tr><td>Enable Wi-Fi Enterprise (WPA2/WPA3, PEAP) </td><td><label class="switch"><input type="checkbox" name="wpa2_eap_enable" id="wpa2_eapid" onchange="changeValue(this.checked, 'set_bool?wpa2_eap_enable=', 'wifi')"><span class="checkbox_slider"></span></label> <span id="status_wpa2_eap"></span></td></tr>
		<tr><td>Anonymous identity (optional)</td><td><input type="text" name="wpa2_eap_identity" id=wpa2_eap_identity_id></td></tr>
		<tr><td>Username</td><td><input type="text" name="wpa2_eap_user" id=wpa2_eap_user_id></td></tr>
		<tr><td>Password</td><td><input type="password" name="wpa2_eap_pass" id=wpa2_eap_pass_id></td></tr>
		<tr><td></td><td class="hint">Uses the network name (SSID) from "Connect to a network". The server certificate is not verified.</td></tr>
		<tr><td></td><td><button class="btn" onclick="setWPA2EAP(document.getElementById('wpa2_eap_identity_id').value, document.getElementById('wpa2_eap_user_id').value, document.getElementById('wpa2_eap_pass_id').value)">Save</button></td></tr>
	</table>
</details>
<script>
	setTimeout(GetDataAndPrintTableWiFi, 500);
	get_data("wifi");
</script>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char page_config_html[] PROGMEM = R"rawliteral(
	<table class="cfg">
		<tr><th colspan="2">Basic settings</th></tr>
		<tr><td title="Unique identifier used to authenticate camera connections to PrusaConnect server. Must match token configured in Prusa web interface.">Connect Token</td><td ><input type="text" name="token" id=tokenid > <button class="btn" onclick="changeValue(encodeURIComponent(document.getElementById('tokenid').value), 'set_token?token=', 'config')">Save</button></td></tr>
		<tr><td title="Unique camera identifier for Prusa Connect. Generated automatically from the camera ID and MAC address.">Fingerprint</td><td id="fingerprint"></td></tr>
		<tr><td title="How often the photo is taken and sent to Prusa Connect. With Save images to microSD enabled, the photo is also saved to the card.">Trigger Interval [s]</td><td ><input type="text" name="refresh" id=refreshid > <button class="btn" onclick="changeValue(document.getElementById('refreshid').value, 'set_int?refresh=', 'config')">Save</button></td></tr>
		<tr><td title="JPEG quality. Higher quality means bigger photos and slower upload.">Image quality</td><td>Low <input type="range" class="slider" name="photo_quality" id=photo_qualityid min="10" max="63" step="1" onchange="changeValue(this.value, 'set_int?photo_quality=', 'config')"> High</td></tr>
		<tr>
			<td title="Image resolution. Higher resolutions use more memory and bandwidth, which reduces framerate in streaming mode.">Photo resolution</td><td><label for="framesize"></label>
				<select class="select" id="framesizeid" name="framesize" onchange="changeValue(this.value, 'set_int?framesize=', 'config')">
					<option value="0">320x240</option>
					<option value="1">352x288</option>
					<option value="2">640x480</option>
					<option value="3">800x600</option>
					<option value="4">1024x768</option>
					<option value="7">1280x720</option>
					<option value="5">1280x1024</option>
					<option value="6">1600x1200</option>
					<option value="8">1920x1080</option>
					<option value="9">2048x1536</option>
					<option value="10">2560x1920</option>
				</select> <span>pixels</span> <span id="camera_name"></span>
			</td>
		</tr>
		<tr>
			<td title="A smaller resolution makes the live view smoother. Photos and the timelapse keep the resolution of the photo.">Live view resolution</td><td>
				<select class="select" id="live_sizeid" name="live_size" onchange="changeValue(this.value, 'set_int?live_size=', 'config')">
					<option value="255">Same as photo</option>
					<option value="0">320x240</option>
					<option value="1">352x288</option>
					<option value="2">640x480</option>
					<option value="3">800x600</option>
					<option value="4">1024x768</option>
					<option value="7">1280x720</option>
					<option value="5">1280x1024</option>
					<option value="6">1600x1200</option>
					<option value="8">1920x1080</option>
					<option value="9">2048x1536</option>
					<option value="10">2560x1920</option>
				</select>
			</td>
		</tr>
		<tr><td title="Overall image brightness adjustment.">Brightness</td><td>Low <input type="range" class="slider" name="brightness" id=brightnessid min="-64" max="64" step="2" onchange="changeValue(this.value, 'set_int?brightness=', 'config')">High</td></tr>
		<tr><td title="Difference between light and dark areas.">Contrast</td><td>Low <input type="range" class="slider" name="contrast" id=contrastid min="-24" max="24" step="1" onchange="changeValue(this.value, 'set_int?contrast=', 'config')"> High</td></tr>
		<tr><td title="Colour saturation">Saturation</td><td>Low <input type="range" class="slider" name="saturation" id=saturationid min="-64" max="64" step="2" onchange="changeValue(this.value, 'set_int?saturation=', 'config')"> High</td></tr>
		<tr>
			<td title="Rotate image to match camera orientation.">Image Rotation</td><td><label for="image_rotation"></label>
				<select class="select" id="image_rotationid" name="image_rotation" onchange="changeValue(this.value, 'set_int?image_rotation=', 'config')">
					<option value="1">0°</option>
					<option value="6">90°</option>
					<option value="3">180°</option>
					<option value="8">270°</option>
				</select>
			</td>
		</tr>
		<tr><td title="Mirror image left-to-right.">Horizontal mirror</td><td><label class="switch"><input type="checkbox" name="hmirror" id=hmirrorid  onchange="changeValue(this.checked, 'set_bool?hmirror=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_hmirror"></span></td></tr>
		<tr><td title="Flip image vertically (upside-down).">Vertical flip</td><td><label class="switch"><input type="checkbox" name="vflip" id=vflipid onchange="changeValue(this.checked, 'set_bool?vflip=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_vflip"></span></td></tr>
		<tr><td title="Turn the LED on or off.">LED light</td><td><label class="switch"><input type="checkbox" name="led" id=ledid onchange="changeValue(this.checked, 'action_led?/led=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_led"></span></td></tr>
		<tr><td title="Flash LED when taking image">LED flash</td><td><label class="switch"><input type="checkbox" name="flash" id=flashid onchange="changeValue(this.checked, 'set_bool?flash=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_flash"></span></td></tr>
		<tr><td title="How long the flash LED is on before the photo is taken.">Flash duration</td><td>Short <input type="range" class="slider" name="flash_time" id=flash_timeid min="50" max="1500" step="50" onchange="changeValue(this.value, 'set_int?flash_time=', 'config')">Long (<span id="flash_time_value"></span> ms)</td></tr>
	</table>
	<details>
		<summary>Advanced settings</summary>
		<table class="cfg">
			<tr class="cam_full_cfg"><td title="Automatic white balance. Adjusts colours to the lighting conditions.">Automatic white balancing</td><td><label class="switch"><input type="checkbox" name="awb" id=awbid  onchange="changeValue(this.checked, 'set_bool?awb=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_awb"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Enable/disable automatic gain adjustment for white balance.">Automatic white balancing gain</td><td><label class="switch"><input type="checkbox" name="awb_gain" id=awb_gainid  onchange="changeValue(this.checked, 'set_bool?awb_gain=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_awb_gain"></span></td></tr>
			<tr>
				<td title="White balance mode.">Automatic white balancing mode</td><td><label for="wb_mode"></label>
					<select class="select" id="wb_modeid" name="wb_mode" onchange="changeValue(this.value, 'set_int?wb_mode=', 'config')">
						<option value="0">Auto</option>
						<option value="1">Sunny</option>
						<option value="2">Office</option>
						<option value="3">Home</option>
					</select>
				</td>
			</tr>
			<tr class="cam_full_cfg"><td title="Automatic Exposure Control: Camera automatically adjusts exposure time based on scene brightness.">Automatic Exposure Control</td><td><label class="switch"><input type="checkbox" name="exposure_ctrl" id=exposure_ctrlid onchange="changeValue(this.checked, 'set_bool?exposure_ctrl=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_exposure_ctrl"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Automatic exposure calculated in the image processor (DSP).">Second-stage Exposure Control (AEC2)</td><td><label class="switch"><input type="checkbox" name="aec2" id=aec2id onchange="changeValue(this.checked, 'set_bool?aec2=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_aec2"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Exposure compensation of the automatic exposure. Only active when Automatic Exposure Control is enabled.">Automatic exposure level</td><td>Dark <input type="range" class="slider" name="ae_level" id=ae_levelid min="-2" max="2" step="1" onchange="changeValue(this.value, 'set_int?ae_level=', 'config')"> Bright</td></tr>
			<tr class="cam_full_cfg"><td title="Manual exposure value of the sensor (0-1200). Only active when Automatic Exposure Control is disabled.">Manual exposure time</td><td>Short <input type="range" class="slider" name="aec_value" id=aec_valueid min="0" max="1200" step="10" onchange="changeValue(this.value, 'set_int?aec_value=', 'config')">Long (<span id="aec_value_value"></span>)</td></tr>
			<tr class="cam_full_cfg"><td title="Automatic Gain Control: Camera adjusts sensor gain (light amplification) automatically.">Automatic gain control</td><td><label class="switch"><input type="checkbox" name="gain_ctrl" id=gain_ctrlid onchange="changeValue(this.checked, 'set_bool?gain_ctrl=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_gain_ctrl"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Manual sensor gain. Only active when Automatic Gain Control is DISABLED. Higher values = more amplification = more noise.">Manual gain control level</td><td>Low <input type="range" class="slider" name="agc_gain" id=agc_gainid min="0" max="30" step="1" onchange="changeValue(this.value, 'set_int?agc_gain=', 'config')">High</td></tr>
			<tr class="cam_full_cfg"><td>Stabilise exposure</td><td><button class="btn" onclick="lockExposure()">Lock exposure to current</button> <span id="lock_exposure_status"></span></td></tr>
			<tr class="cam_full_cfg"><td></td><td class="hint">Freezes exposure &amp; gain at the current auto level to stop the image swinging bright/dark on a fixed scene. Turn the two "Automatic..." switches above back on to resume auto.</td></tr>
			<tr class="cam_full_cfg"><td>Saved settings</td><td><button class="btn" onclick="camSave()">Save current</button> <button class="btn" onclick="camLoad()">Load last saved</button> <span id="cam_preset_status"></span></td></tr>
			<tr class="cam_full_cfg"><td></td><td class="hint">Save banks the current brightness/contrast/saturation/exposure/gain/white-balance so you can tune freely and restore this baseline with Load last saved.</td></tr>
			<tr class="cam_full_cfg"><td title="Bad Pixel Correction: Removes dead/stuck pixels from sensor. Usually enabled.">Bad pixel correction</td><td><label class="switch"><input type="checkbox" name="bpc" id=bpcid onchange="changeValue(this.checked, 'set_bool?bpc=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_bpc"></span></td></tr>
			<tr class="cam_full_cfg"><td title="White Pixel Correction: Corrects white pixel defects (always-on pixels). Usually enabled.">White pixel correction</td><td><label class="switch"><input type="checkbox" name="wpc" id=wpcid onchange="changeValue(this.checked, 'set_bool?wpc=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_wpc"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Raw Gamma Correction: Applies gamma correction to raw sensor data before processing. Affects contrast in shadows/highlights.">Raw gamma correction</td><td><label class="switch"><input type="checkbox" name="raw_gama" id=raw_gamaid onchange="changeValue(this.checked, 'set_bool?raw_gama=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_raw_gama"></span></td></tr>
			<tr class="cam_full_cfg"><td title="Lens shading correction. Brightens the darker corners of the image (vignetting).">Lens correction</td><td><label class="switch"><input type="checkbox" name="lenc" id=lencid onchange="changeValue(this.checked, 'set_bool?lenc=', 'config')"><span class="checkbox_slider"></span></label> <span id="status_lensc"></span></td></tr>
		</table>
	</details>
<script>
	get_data("config");
</script>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char page_system_html[] PROGMEM = R"rawliteral(
	
        <table class="cfg">
            <tr><th colspan="2">Status</th></tr>
            <tr><td>Prusa Connect Status</td><td id="last_upload_status"></td></tr>
            <tr><td>Wi-Fi mode</td><td id="wifi_mode"></td></tr>
			<tr><td>Wi-Fi service AP SSID</td><td id="service_ap_ssid"></td></tr>
            <tr><td>Uptime</td><td id="uptime"></td></tr>
			<tr><td>ESP32 Temperature</td><td id="mcu_temp"></td></tr>
			<tr><th colspan="2">Firmware</th></tr>
            <tr><td>Version</td><td id="sw_ver"></td></tr>
			<tr><td>Variant</td><td id="sw_variant"></td></tr>
			<tr><td>Build</td><td id="sw_build"></td></tr>
			<tr><td>FW File</td><td id="fw_file"></td></tr>

			<tr><th colspan="2">Configuration</th></tr>
			<tr><td>Camera name & mDNS record</td><td ><input type="text" name="mdns" id=mdnsid ><span>.local</span> <button class="btn" onclick="changeValue(document.getElementById('mdnsid').value, 'set_mdns?mdns=', 'system')">Save</button></td></tr>
			<tr>
			    <td>Log level</td><td><label for="loglevel"></label>
				<select class="select" id="loglevelid" name="loglevel" onchange="changeValue(this.value, 'set_int?log_level=', 'system')">
					<option value="0">Error</option>
					<option value="1">Warning</option>
					<option value="2">Info</option>
					<option value="3">Verbose</option>
				</select>
			   </td>
		   </tr>
		   <tr><td>Get logs</td><td ><button class="btn" onclick="window.open('get_logs')">Get logs</button></td></tr>
		   <tr><td>Boot log</td><td ><button class="btn" onclick="window.open('get_bootlog')">Boot log</button></td></tr>
		   <tr><td>Error log</td><td ><button class="btn" onclick="window.open('get_errorlog')">Error log</button></td></tr>
		   <tr><td>Routine log messages</td><td><label class="switch"><input type="checkbox" name="routine_log" id=routine_logid onchange="changeValue(this.checked ? 'on' : 'off', 'routine_log?', 'system')"><span class="checkbox_slider"></span></label> <span id="status_routine_log"></span></td></tr>
		   <tr><th colspan="2">Micro SD card</th></tr>
		   <tr><td>Card status</td><td id="sd_status"></td></tr>
		   <tr><td>Capacity</td><td><span id="sd_total"></span> MB</td></tr>
		   <tr><td>Available</td><td><div class="progress-container"><div class="progress-bar" id="progress_bar_sd_free">0%</div></div></td></tr>
		   <tr><td>Used</td><td><div class="progress-container"><div class="progress-bar" id="progress_bar_sd_used">0%</div></div></td></tr>
		   <tr><td>Recover card</td><td><button class="btn" onclick="sdFormat()">Recover / Reformat SD</button> <span id="sd_format_status"></span></td></tr>
		   <tr><td></td><td class="hint">Use only if the card is unreadable/corrupt. Reformats it to FAT32 (erases all files) so it works again - no Windows needed. A card that already works is left untouched.</td></tr>
        </table>
    
    
        <table class="cfg">
            <tr><th colspan="2">Firmware update (local file)</th></tr>
            <tr><td>Status</td><td><span id="status">Ready</span></td></tr>
			<tr><td>Progress</td><td><div class="progress-container"><div class="progress-bar" id="myProgressBar">0%</div></div></td></tr>
            <tr><td>Firmware .bin</td><td><input type="file" id="firmwareInput" accept=".bin" onchange="fwFileChanged()"></td></tr>
            <tr><td></td><td><input type="submit" class="btn" id="fwUpdateBtn" value="Update from File" onclick="uploadFile()" disabled></td></tr>
            <tr><td></td><td class="hint">Pick the compiled <b>ESP32_PrusaConnectCam.ino.bin</b> from the Arduino build folder (Sketch &rarr; Export Compiled Binary).</td></tr>
        </table>
    
<script>
    var updateCompleted = false;
	clearInterval(window.updateInterval);
	var updateInterval = setInterval(updateProgress, 800);
	get_data("system");
</script>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char page_temperature_html[] PROGMEM = R"rawliteral(
	
		<table class="cfg">
			<tr><th colspan="2">External temperature sensor DHT22/DHT11</th></tr>
			<tr><td>Enable sensors</td><td><label class="switch"><input type="checkbox" name="extsens_en" id="extsetsid" onchange="changeValue(this.checked, 'set_bool?extsens_enable=', 'temp')"><span class="checkbox_slider"></span></label> <span id="status_extsens"></span></td></tr>
            <tr><td>Sensor status: </td><td id="extsens_stat"></td></tr>
            <tr>
			    <td>Temperature Unit</td><td><label for="temp_unit"></label>
				<select class="select" id="temp_unitid" name="temp_unit" onchange="changeValue(this.value, 'set_int?temp_unit=', 'temp')">
					<option value="0">Celsius</option>
					<option value="1">Fahrenheit</option>
				</select>
			   </td>
		    </tr>
			<tr><td>Temperature</td><td id="ext_temp"></td></tr>
            <tr><td>Humidity</td><td id="ext_hum"></td></tr>
		</table>
	
<script>
	get_data("temp");
</script>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char styles_css[] PROGMEM = R"rawliteral(
:root {
    --accent: #fa6831;
    --accent-dark: #b93c0b;
    --text: #2a2a2a;
    --muted: #666;
    --line: #ddd;
    --soft: #f5f5f5;
    --around: 224px;
}
* {
    box-sizing: border-box;
}
[hidden] {
    display: none !important;
}
body {
    margin: 0;
    font: 14px/1.4 sans-serif;
    color: var(--text);
    background: white;
}
h2 {
    margin: 18px 0 6px;
    font-size: 16px;
}
.panel > h2:first-child, .panel > .cfg:first-child tr:first-child th {
    margin-top: 0;
    padding-top: 0;
}
p {
    margin: 6px 0;
}
a {
    color: var(--accent-dark);
}
.hint {
    color: var(--muted);
    font-size: 13px;
}
:focus-visible {
    outline: 2px solid var(--accent-dark);
    outline-offset: 2px;
}
/* header */
header {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 8px 24px;
    padding: 4px 24px;
    border-bottom: 1px solid var(--line);
}
#logo {
    height: 32px;
    max-width: 200px;
}
.top_bar {
    display: flex;
    gap: 16px;
}
div.top_bar {
    margin-left: auto;
}
.top_bar a, .top_btn {
    color: var(--text);
    text-decoration: none;
    font: bold 13px/1.5 sans-serif;
}
.top_bar a:hover, .top_btn:hover {
    color: var(--accent-dark);
}
.top_btn {
    display: flex;
    align-items: center;
    gap: 6px;
    min-height: 36px;
    padding: 4px;
    border: 0;
    background: none;
    cursor: pointer;
}
/* photo on the left stays visible, settings on the right */
main {
    display: grid;
    grid-template-columns: minmax(0, 1.15fr) minmax(0, 1fr);
    gap: 28px;
    align-items: start;
    max-width: 1600px;
    margin: 0 auto;
    padding: 12px 24px;
}
#view {
    position: sticky;
    top: 12px;
}
#viewer {
    position: relative;
    display: flex;
    align-items: center;
    justify-content: center;
    min-height: 200px;
    overflow: hidden;
    border-radius: 6px;
    background: #1d1d1d;
}
#photo {
    display: block;
    width: 100%;
    /* 100vh - everything above and below the photo, so the page fits the window */
    max-height: calc(100vh - var(--around));
    min-height: 200px;
    object-fit: contain;
    cursor: zoom-in;
}
#viewer.full {
    position: fixed;
    inset: 0;
    z-index: 10;
    border-radius: 0;
}
#viewer.full #photo {
    max-height: 100vh;
    cursor: zoom-out;
}
#photo_empty {
    color: #ccc;
}
#live_badge {
    position: absolute;
    top: 10px;
    left: 10px;
    padding: 2px 8px;
    border-radius: 4px;
    background: #c62828;
    color: white;
    font: bold 12px/1.5 sans-serif;
}
#photo_info {
    margin: 6px 0 8px;
    font-variant-numeric: tabular-nums;
}
#player {
    display: flex;
    align-items: center;
    gap: 10px;
    margin-bottom: 8px;
}
#player .slider {
    flex: 1;
    max-width: none;
    min-width: 0;
}
#player .btn:first-child {
    min-width: 76px;
}
/* the player needs one more row */
#view:has(#player:not([hidden])) {
    --around: 264px;
}
.notice {
    margin: 0 0 12px;
    padding: 8px 12px;
    border-left: 4px solid var(--accent);
    background: #fff3ee;
}
#offline {
    margin: 12px 24px 0;
}
.notice.error {
    border-color: #c62828;
    background: #fdecec;
}
/* buttons */
.btn_row {
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
    margin: 8px 0;
}
.btn {
    display: inline-block;
    min-height: 32px;
    padding: 5px 12px;
    border: 1px solid #343a40;
    border-radius: 5px;
    background: white;
    color: black;
    font: bold 13px/1.5 sans-serif;
    text-decoration: none;
    cursor: pointer;
}
.btn:hover, .btn.primary {
    border-color: var(--accent-dark);
    background: var(--accent-dark);
    color: white;
}
.btn.primary:hover:not(:disabled) {
    background: #8f2d07;
}
.btn:disabled {
    border-color: #bbb;
    background: var(--soft);
    color: #888;
    cursor: default;
}
/* tabs */
#links {
    position: sticky;
    top: 0;
    z-index: 5;
    display: flex;
    gap: 4px 18px;
    flex-wrap: wrap;
    margin-bottom: 12px;
    border-bottom: 1px solid var(--line);
    background: white;
}
#links a {
    padding: 5px 0;
    border-bottom: 3px solid transparent;
    color: var(--text);
    font-weight: bold;
    text-decoration: none;
    white-space: nowrap;
}
#links a:hover {
    color: var(--accent-dark);
}
#links a.active {
    border-color: var(--accent);
}
/* settings: label on the left, value on the right */
.cfg {
    width: 100%;
    border-collapse: collapse;
    table-layout: fixed;
}
.cfg td {
    padding: 2px 12px 2px 0;
    vertical-align: middle;
    overflow-wrap: anywhere;
}
.cfg td:first-child {
    width: 34%;
    color: var(--muted);
}
#fingerprint {
    font-size: 13px;
}
.cfg .btn {
    margin: 2px 0;
}
.cfg th {
    padding: 12px 0 4px;
    font-size: 16px;
    text-align: left;
}
td[title] {
    cursor: help;
}
input[type=text], input[type=password], select {
    max-width: 100%;
    min-height: 30px;
    padding: 3px 8px;
    border: 1px solid #888;
    border-radius: 4px;
    background: white;
    color: var(--text);
    font: 14px sans-serif;
}
input[type=text], input[type=password] {
    width: 220px;
}
input[type=file] {
    max-width: 100%;
}
.password {
    white-space: nowrap;
}
.password input {
    width: calc(100% - 64px);
    max-width: 220px;
}
.toggle-password {
    margin-left: 6px;
    vertical-align: middle;
    cursor: pointer;
}
details {
    margin-top: 10px;
    border-top: 1px solid var(--line);
}
summary {
    padding: 12px 0;
    font-weight: bold;
    cursor: pointer;
}
/* switch */
.switch {
    position: relative;
    display: inline-block;
    width: 40px;
    height: 22px;
    vertical-align: middle;
}
.switch input {
    position: absolute;
    width: 100%;
    height: 100%;
    margin: 0;
    opacity: 0;
    cursor: pointer;
}
.checkbox_slider {
    position: absolute;
    inset: 0;
    border-radius: 11px;
    background: #999;
    transition: background .2s;
    pointer-events: none;
}
.checkbox_slider:before {
    position: absolute;
    top: 3px;
    left: 3px;
    width: 16px;
    height: 16px;
    border-radius: 50%;
    background: white;
    content: "";
    transition: transform .2s;
}
input:checked + .checkbox_slider {
    background: var(--accent-dark);
}
input:checked + .checkbox_slider:before {
    transform: translateX(18px);
}
input:focus-visible + .checkbox_slider {
    outline: 2px solid var(--accent-dark);
    outline-offset: 2px;
}
/* slider */
.range_row {
    display: flex;
    align-items: center;
    gap: 12px;
}
.range_row .slider {
    flex: 1;
    max-width: 420px;
}
.slider {
    -webkit-appearance: none;
    appearance: none;
    width: 150px;
    max-width: 55%;
    height: 10px;
    margin: 8px 4px;
    border-radius: 5px;
    background: #d3d3d3;
    vertical-align: middle;
}
.slider::-webkit-slider-thumb {
    -webkit-appearance: none;
    width: 20px;
    height: 20px;
    border-radius: 50%;
    background: var(--accent);
    cursor: pointer;
}
.slider::-moz-range-thumb {
    width: 20px;
    height: 20px;
    border: 0;
    border-radius: 50%;
    background: var(--accent);
    cursor: pointer;
}
/* position of the zoom */
#pt_frame {
    position: relative;
    width: 200px;
    height: 150px;
    border: 1px solid #888;
    background: #e9e9e9;
    touch-action: none;
}
#pt_crop {
    position: absolute;
    top: 0;
    left: 0;
    width: 100%;
    height: 100%;
    border: 2px solid var(--accent-dark);
    background: rgba(250, 104, 49, .2);
}
/* Wi-Fi networks */
#wifi_ntw {
    width: 100%;
    margin: 8px 0;
    border-collapse: collapse;
    font-size: 14px;
}
#wifi_ntw th, #wifi_ntw td {
    padding: 7px 8px 7px 0;
    border-bottom: 1px solid var(--line);
    text-align: left;
    overflow-wrap: anywhere;
}
#wifi_ntw img, #main-wifi-signal img {
    width: 19px;
    height: 12px;
    margin-right: 6px;
}
/* progress bar */
.progress-container {
    max-width: 260px;
    background: #ddd;
}
.progress-bar {
    width: 0;
    height: 18px;
    padding-left: 4px;
    background: var(--accent);
    color: var(--text);
    font-size: 12px;
    line-height: 18px;
    white-space: nowrap;
}
/* message */
#toast {
    position: fixed;
    bottom: 24px;
    left: 50%;
    z-index: 20;
    max-width: 90vw;
    padding: 10px 18px;
    border-radius: 6px;
    background: #222;
    color: white;
    transform: translateX(-50%);
    visibility: hidden;
}
#toast.show {
    visibility: visible;
}
/* footer */
footer {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 8px 24px;
    margin-top: 0;
    padding: 6px 24px;
    background: var(--soft);
    color: var(--muted);
    font-size: 12px;
}
footer img {
    display: block;
    width: 18px;
}
footer span a {
    margin-right: 12px;
    color: inherit;
}
@media (max-width: 900px) {
    header, main {
        padding-left: 14px;
        padding-right: 14px;
    }
    body, input[type=text], input[type=password], select {
        font-size: 16px;
    }
    main {
        grid-template-columns: minmax(0, 1fr);
        gap: 20px;
    }
    #view {
        position: static;
    }
    #photo {
        max-height: 60vh;
    }
    #view .btn_row {
        display: grid;
        grid-template-columns: 1fr 1fr;
    }
    #links {
        flex-wrap: nowrap;
        overflow-x: auto;
    }
    .btn, #links a {
        min-height: 42px;
        padding-top: 9px;
        padding-bottom: 9px;
    }
}
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char scripts_js[] PROGMEM = R"rawliteral(
/* ----- helpers ----- */
var toastTimer = null;

function toast(text) {
	var el = document.getElementById('toast');
	el.innerText = text;
	el.classList.add('show');
	clearTimeout(toastTimer);
	toastTimer = setTimeout(function() { el.classList.remove('show'); }, 5000);
}

/* GET request, the page stays usable in the meantime. ok(text) is called only after success */
function request(url, ok) {
	return fetch(url).then(function(r) {
		return r.text().then(function(text) {
			if (!r.ok) { throw new Error(text); }
			if (ok) { ok(text); }
		});
	}).catch(function(e) {
		toast((e instanceof TypeError) ? 'Camera is not reachable' : e.message);
	});
}

function show(id, visible) {
	document.getElementById(id).hidden = !visible;
}

function setText(id, text) {
	document.getElementById(id).innerText = text;
}

/* ----- photo and live view ----- */
var live = false;          /* live view in this window */
var liveRunning = false;   /* the camera confirmed the stream */
var liveStart = 0;
var liveEnd = 0;
var photoId = null;        /* shown photo, see PhotoId in camera.cpp */
var photoUrl = null;
var photoTime = null;
var photoLoading = false;
var photoWaiting = null;   /* timeout of the requested photo */
var photoTimer = null;
var pollTimer = null;
var pollErrors = 0;
var state = null;          /* last answer of /status */

function poll() {
	clearTimeout(pollTimer);
	pollTimer = null;
	/* the camera has enough work with the new firmware */
	if (document.hidden || uploadingFirmware) {
		pollTimer = setTimeout(poll, 2000);
		return;
	}
	var ctrl = new AbortController();
	var timeout = setTimeout(function() { ctrl.abort(); }, 8000);
	fetch('/status', { cache: 'no-store', signal: ctrl.signal })
		.then(function(r) {
			if (!r.ok) { throw new Error(r.status); }
			return r.json();
		})
		.then(function(s) {
			pollErrors = 0;
			show('offline', false);
			applyState(s);
		})
		.catch(function() {
			if (++pollErrors >= 3) { show('offline', true); }
		})
		.finally(function() {
			clearTimeout(timeout);
			clearTimeout(pollTimer);
			pollTimer = setTimeout(poll, 2000);
		});
}

function applyState(s) {
	state = s;
	setText('refreshInterval', s.interval);
	setText('upload_status', s.upload || '-');
	show('af_controls', s.af);
	show('af_none', !s.af);

	setText('tl_status', s.tl_rec ? 'recording, ' + s.tl_frames + ' frames' : 'not recording');
	setText('tl_btn', s.tl_rec ? 'Stop recording' : 'Start recording');
	document.getElementById('tl_btn').disabled = !s.sd;
	if (!s.sd) { setText('tl_status', 'no SD card'); }
	setText('pl_status', s.printer || '-');
	document.getElementById('tl_show').disabled = !s.tl_play || tl.open;
	setText('tl_show', s.tl_rec ? 'Show recording so far' : 'Show last recording');
	if (tl.open && (!s.tl_play || (s.tl_name != tl.name))) { tlClose(); }
	if (tl.open) { tlRange(s.tl_play); }
	document.getElementById('pl_autoid').checked = s.tl_auto;
	document.getElementById('timelapsid').checked = s.save_photos;

	if (live) {
		if (s.stream) {
			liveRunning = true;
		} else if (liveRunning || (Date.now() - liveStart > 10000)) {
			/* e.g. restart of the camera, the browser does not report the end of the stream */
			setLive(false);
			toast('Live view ended');
		}
	} else if (s.photo_ready && (s.photo_id !== photoId)) {
		loadPhoto(s.photo_id, Date.now() - s.photo_age);
	}
	renderView();
}

/* the photo is loaded completely before it is shown, the old one stays visible in the meantime */
function loadPhoto(id, time) {
	if (photoLoading) { return; }
	photoLoading = true;
	fetch('/saved-photo.jpg?id=' + id, { cache: 'no-store' })
		.then(function(r) {
			if (!r.ok) { throw new Error(r.status); }
			return r.blob();
		})
		.then(function(blob) {
			var old = photoUrl;
			photoUrl = URL.createObjectURL(blob);
			photoId = id;
			photoTime = time;
			clearTimeout(photoWaiting);
			photoWaiting = null;
			if (!live && !tl.open) { document.getElementById('photo').src = photoUrl; }
			if (old) { URL.revokeObjectURL(old); }
			renderView();
		})
		.catch(function() { /* next try with the next /status */ })
		.finally(function() { photoLoading = false; });
}

function ageText(ms) {
	var s = Math.max(0, Math.round(ms / 1000));
	if (s < 60) { return s + ' s ago'; }
	if (s < 3600) { return Math.floor(s / 60) + ' min ago'; }
	return Math.floor(s / 3600) + ' h ago';
}

function renderView() {
	/* shortly after the end of the own live view the camera can still report the stream */
	var other = !live && !!state && state.stream && (Date.now() - liveEnd > 6000);
	show('photo', live || tl.open || photoUrl);
	show('photo_empty', !live && !tl.open && !photoUrl);
	show('player', tl.open);
	setText('tl_pause', tl.paused ? 'Play' : 'Pause');
	show('live_badge', live);
	setText('live_badge', liveRunning ? 'LIVE' : 'Connecting...');
	setText('live_btn', live ? 'Stop live view' : 'Start live view');
	document.getElementById('live_btn').disabled = other;
	document.getElementById('capture_btn').disabled = live || tl.open || other || (photoWaiting !== null);
	setText('capture_btn', (photoWaiting !== null) ? 'Taking photo...' : 'Take photo');
	document.getElementById('download_btn').disabled = live || tl.open || !photoUrl;

	var info = ' ';
	if (live) {
		info = 'Live view';
		var img = document.getElementById('photo');
		if (liveRunning && img.naturalWidth) { info += ', ' + img.naturalWidth + 'x' + img.naturalHeight; }
		if (liveRunning && state.fps > 0) { info += ', ' + state.fps + ' frames per second'; }
	} else if (tl.open) {
		info = 'Timelapse, frame ' + (tl.pos + 1) + ' of ' + tl.count;
	} else if (photoTime) {
		info = 'Taken ' + new Date(photoTime).toLocaleString([], { dateStyle: 'medium', timeStyle: 'medium' }) + ' (' + ageText(Date.now() - photoTime) + ')';
	}
	setText('photo_info', info);

	var note = '';
	if (other) {
		note = 'The live view is open in another window. Only one can run at a time.';
	}
	setText('view_note', note);
	show('view_note', note != '');
}

function setLive(on) {
	var img = document.getElementById('photo');
	if (on) { tlClose(); }
	live = on;
	liveRunning = false;
	if (on) {
		liveStart = Date.now();
		clearTimeout(photoWaiting);
		photoWaiting = null;
		img.src = '/stream.mjpg?t=' + liveStart;
	} else {
		/* the camera takes a new photo after the end of the stream. Safari does not close it with the new address */
		request('/stream_stop');
		if (photoUrl) { img.src = photoUrl; } else { img.removeAttribute('src'); }
		liveEnd = Date.now();
	}
	renderView();
}

/* new photo after a change of the settings. Several changes at once need only one photo */
function requestPhoto(delay) {
	if (live) { return; }
	clearTimeout(photoTimer);
	photoTimer = setTimeout(function() {
		request('/action_capture', function() {
			if (live) { return; }
			clearTimeout(photoWaiting);
			photoWaiting = setTimeout(function() {
				photoWaiting = null;
				toast('The camera did not take a new photo');
				renderView();
			}, 25000);
			renderView();
		});
	}, delay);
}

function sendPhoto() {
	request('/action_send', function() { toast('Sending a new photo to Prusa Connect'); });
}

function downloadPhoto() {
	var t = new Date(photoTime - new Date(photoTime).getTimezoneOffset() * 60000);
	var a = document.createElement('a');
	a.href = photoUrl;
	a.download = 'photo_' + t.toISOString().slice(0, 19).replace('T', '_').replace(/:/g, '-') + '.jpg';
	document.body.appendChild(a);
	a.click();
	a.remove();
}

function openImage() {
	document.getElementById('viewer').classList.toggle('full');
}

/* ----- timelapse player: frames of the running or last recording in place of the photo ----- */
var tl = { open: false, paused: true, pos: 0, count: 0, name: '', run: 0 };
var TL_FRAME_TIME = 100;   /* [ms], TIMELAPS_VIDEO_FPS in mcu_cfg.h */
var TL_MAX_FRAMES = 200;   /* longer recordings are played with a bigger step */

function tlRange(count) {
	tl.count = count;
	var el = document.getElementById('tl_pos');
	el.max = count - 1;
	el.value = tl.pos;
	sliderCheck();
}

function tlLoad(n) {
	var img = new Image();
	img.src = '/tl_frame?n=' + n + '&f=' + encodeURIComponent(tl.name);
	return img.decode().then(function() { return img.src; });
}

function tlShow(n, src) {
	tl.pos = n;
	document.getElementById('photo').src = src;
	document.getElementById('tl_pos').value = n;
	sliderCheck();
	renderView();
}

function tlOpen() {
	if (live) { setLive(false); }
	tl.open = true;
	tl.name = state.tl_name;
	tl.pos = 0;
	document.getElementById('tl_show').disabled = true;
	tlRange(state.tl_play);
	tlPause(false);
	/* on a phone the photo is above the tabs */
	document.getElementById('view').scrollIntoView({ block: 'nearest' });
}

function tlClose() {
	if (!tl.open) { return; }
	tl.open = false;
	tl.paused = true;
	tl.run++;
	var img = document.getElementById('photo');
	if (photoUrl) { img.src = photoUrl; } else { img.removeAttribute('src'); }
	document.getElementById('tl_show').disabled = !state.tl_play;
	renderView();
}

/* tl.run: a new start, seek or close ends the previous loop */
function tlPause(paused) {
	tl.paused = paused;
	var run = ++tl.run;
	renderView();
	if (paused) { return; }

	var step = Math.ceil(tl.count / TL_MAX_FRAMES);
	var first = (tl.pos >= tl.count - 1) ? 0 : tl.pos;
	var next = tlLoad(first);
	function play(n) {
		var after = (n < tl.count - 1) ? Math.min(n + step, tl.count - 1) : -1;
		var frame = next;
		var time = Date.now();
		frame.then(function(src) {
			if (run != tl.run) { return; }
			tlShow(n, src);
			if (after < 0) {
				tl.paused = true;
				renderView();
				return;
			}
			/* the next frame is loaded while this one is shown */
			next = tlLoad(after);
			next.catch(function() {});
			setTimeout(function() { if (run == tl.run) { play(after); } }, Math.max(0, TL_FRAME_TIME - (Date.now() - time)));
		}).catch(function() { tlError(run); });
	}
	play(first);
}

function tlError(run) {
	if (run != tl.run) { return; }
	tl.paused = true;
	tl.run++;
	toast('The timelapse frame could not be loaded');
	renderView();
}

/* only the last position of the slider is loaded, the camera reads one frame at a time */
var tlSeekNext = null;
var tlSeekBusy = false;

function tlSeek(n) {
	tl.paused = true;
	tl.run++;
	tl.pos = n;
	tlSeekNext = n;
	renderView();
	if (tlSeekBusy) { return; }
	(function load() {
		var pos = tlSeekNext;
		var run = tl.run;
		tlSeekNext = null;
		tlSeekBusy = true;
		tlLoad(pos).then(function(src) {
			if (run == tl.run) { tlShow(pos, src); }
		}).catch(function() { tlError(run); }).then(function() {
			tlSeekBusy = false;
			if ((tlSeekNext !== null) && tl.open) { load(); }
		});
	})();
}

/* ----- header ----- */
function toggleLight() {
	request('/action_led', function() { get_data(dataPage); });
}

function reboot() {
	if (!confirm('Restart the camera?')) { return; }
	request('/action_reboot', function() { toast('The camera restarts. This page continues automatically.'); });
}

/* ----- timelapse and printer ----- */
function tlVideo() {
	request('/tl_video?' + (state && state.tl_rec ? 'stop' : 'start'), function(text) { toast(text); poll(); });
}

function savePhotos(on) {
	request('set_bool?timelaps_enable=' + on, poll);
}

function plAuto(on) {
	request('/pl_auto?' + (on ? 'on' : 'off'), poll);
}

function plConfig() {
	request('/pl_config', function(text) {
		var p = text.split(';');
		document.getElementById('pl_ip').value = p[0];
		document.getElementById('pl_key').placeholder = (p[1] == '1') ? '(saved)' : '(not set)';
	});
}

function plSave() {
	var key = document.getElementById('pl_key');
	request('/pl_config?ip=' + encodeURIComponent(document.getElementById('pl_ip').value) + '&key=' + encodeURIComponent(key.value), function(text) {
		toast(text);
		key.value = '';
		plConfig();
	});
}

/* ----- tabs ----- */
var dataPage = '';         /* parameter of get_data() for the open tab */
var PAGES = {
	camera: ['page_config.html', 'config'],
	wifi: ['page_wifi.html', 'wifi'],
	auth: ['page_auth.html', 'auth'],
	system: ['page_system.html', 'system'],
	temperature: ['page_temperature.html', 'temp'],
	license: ['license.html', ''],
	gtac: ['gtac.html', ''],
	privacypolicy: ['privacypolicy.html', ''],
	cookie: ['cookie.html', '']
};

function openTab() {
	var name = location.hash.slice(1);
	var page = PAGES[name];
	if (!page && (name != 'timelapse')) { name = 'control'; }
	show('panel_control', name == 'control');
	show('panel_timelapse', name == 'timelapse');
	show('content', !!page);
	$('#links a').each(function() { this.classList.toggle('active', this.hash == '#' + name); });
	dataPage = page ? page[1] : '';
	/* narrow screen: the open tab can be outside of the visible part of the bar */
	var active = document.querySelector('#links .active');
	if (active) { active.parentNode.scrollLeft = active.offsetLeft - 60; }
	if (page) {
		$('#content').empty().load(page[0], function(text, status) {
			if (status == 'error') { $('#content').text('The page could not be loaded. Please try again.'); }
		});
	} else if (name == 'control') {
		ptUpdateSize();
	}
}

$(function() {
	window.addEventListener('hashchange', openTab);
	document.addEventListener('visibilitychange', function() { if (!document.hidden) { poll(); } });
	document.addEventListener('keydown', function(e) { if (e.key == 'Escape') { document.getElementById('viewer').classList.remove('full'); } });
	document.getElementById('photo').addEventListener('error', function() {
		if (live) {
			setLive(false);
			toast('Live view could not be started');
		}
	});
	document.addEventListener('input', function(e) { if (e.target.classList.contains('slider')) { sliderFill(e.target); } });
	setInterval(renderView, 1000);
	openTab();
	get_data();
	afStatus();
	plConfig();
	zoomInit();
	ptInit();
	poll();
});

/* change of one setting. Image settings: take a new photo, the result is visible right away */
function changeValue(val, url, reload) {
	request(url + val, function(text) {
		if (/^set_int\?(refresh|ipcfg)=|^set_token|^set_mdns|^set_bool\?wpa2_eap_enable=/.test(url)) {
			toast(text);
		}
		get_data(reload);
		if (/photo_quality|framesize|brightness|contrast|saturation|rotation|mirror|vflip|lenc|exposure|awb|wb_mode|aec|ae_level|gain|bpc|wpc|raw_gama/.test(url)) {
			requestPhoto(500);
		}
	});
}


/* ----- settings ----- */
function get_data(val) {
	jQuery.ajax({
		url: 'json_input',
		type: 'GET',
		timeout: 5000,
		success: function(data) {
			var obj = JSON.parse(data);
			document.getElementById('light_icon').src = (obj.led == "true") ? 'light-on-icon.svg' : 'light-off-icon.svg';
			document.title = obj.mdns;
			
			/* another tab was opened in the meantime */
			if (val && val != dataPage) { return; }

			if (val == "config") {
				$("#fingerprint").text(obj.fingerprint);
				document.getElementById('tokenid').value = obj.token;
				document.getElementById('refreshid').value = obj.refreshInterval;
				document.getElementById('photo_qualityid').value = obj.photoquality;
				$("#camera_name").text(obj.camera_name ? "(" + obj.camera_name + ")" : "");
				document.getElementById('framesizeid').value = obj.framesize;
				$('#framesizeid option').each(function() { this.hidden = this.disabled = !(obj.framesizes & (1 << this.value)); });
				/* not bigger than the photo */
				$('#live_sizeid option').each(function() { this.hidden = this.disabled = (this.value != 255) && ((this.value == obj.framesize) || !(obj.live_sizes & (1 << this.value))); });
				document.getElementById('live_sizeid').value = (obj.live_size == obj.framesize) ? 255 : obj.live_size;
				document.getElementById('brightnessid').value = obj.brightness;
				document.getElementById('contrastid').value = obj.contrast;
				document.getElementById('saturationid').value = obj.saturation;
				document.getElementById('image_rotationid').value = obj.image_rotation;
				document.getElementById('hmirrorid').checked = obj.hmirror;
				document.getElementById('vflipid').checked = obj.vflip;
				document.getElementById('lencid').checked = obj.lensc;
				document.getElementById('exposure_ctrlid').checked = obj.exposure_ctrl;
				document.getElementById('awbid').checked = obj.awb;
				document.getElementById('awb_gainid').checked = obj.awb_gain;
				document.getElementById('wb_modeid').value = obj.wb_mode;
				document.getElementById('ledid').checked = obj.led;
				document.getElementById('flashid').checked = obj.flash;
				document.getElementById('flash_timeid').value = obj.flash_time;
				document.getElementById('bpcid').checked = obj.bpc;
				document.getElementById('wpcid').checked = obj.wpc;
				document.getElementById('raw_gamaid').checked = obj.raw_gama;
				document.getElementById('aec2id').checked = obj.aec2;
				document.getElementById('ae_levelid').value = obj.ae_level;
				document.getElementById('aec_valueid').value = obj.aec_value;
				document.getElementById('gain_ctrlid').checked = obj.gain_ctrl;
				document.getElementById('agc_gainid').value = obj.agc_gain;
				document.getElementById("flash_time_value").innerText = obj.flash_time;
				document.getElementById("aec_value_value").innerText = obj.aec_value;
				$("#status_hmirror").text((obj.hmirror == "true") ? "On" : "Off");
				$("#status_vflip").text((obj.vflip == "true") ? "On" : "Off");
				$("#status_lensc").text((obj.lensc == "true") ? "On" : "Off");
				$("#status_exposure_ctrl").text((obj.exposure_ctrl == "true") ? "On" : "Off");
				$("#status_awb").text((obj.awb == "true") ? "On" : "Off");
				$("#status_awb_gain").text((obj.awb_gain == "true") ? "On" : "Off");
				$("#status_led").text((obj.led == "true") ? "On" : "Off");
				$("#status_flash").text((obj.flash == "true") ? "On" : "Off");
				$("#status_bpc").text((obj.bpc == "true") ? "On" : "Off");
				$("#status_wpc").text((obj.wpc == "true") ? "On" : "Off");
				$("#status_raw_gama").text((obj.raw_gama == "true") ? "On" : "Off");
				$("#status_aec2").text((obj.aec2 == "true") ? "On" : "Off");
				$("#status_gain_ctrl").text((obj.gain_ctrl == "true") ? "On" : "Off");
				$('.cam_full_cfg').toggle(obj.cam_full_cfg == "true");
				sliderCheck();
			}

			if (val == "auth") {
				document.getElementById('authid').checked = obj.auth;
				$("#status_auth").text((obj.auth == "true") ? "On" : "Off");
				document.getElementById('auth_username').value = obj.auth_username;
			}

			if (val == "wifi") {
				document.getElementById('serviceapid').checked = obj.serviceap;
				$("#status_serviceap").text((obj.serviceap == "true") ? "On" : "Off");
				document.getElementById('wpa2_eapid').checked = (obj.wpa2_eap == "true");
				$("#status_wpa2_eap").text((obj.wpa2_eap == "true") ? "On" : "Off");
				document.getElementById('wpa2_eap_identity_id').value = obj.wpa2_eap_identity;
				document.getElementById('wpa2_eap_user_id').value = obj.wpa2_eap_user;
				$("#ssid").text(obj.ssid);
				$("#rssi").text(obj.rssi);
				$("#rssi_percentage").text(obj.rssi_percentage);
				$("#ip").text(obj.ip);
				$("#mdns").text(obj.mdns);
				$("#wifi_network_status").text(obj.wifi_network_status);
				document.getElementById('ipcfgid').value = obj.ip_cfg;
				document.getElementById('net_ip_id').value = obj.net_ip;
				document.getElementById('net_mask_id').value = obj.net_mask;
				document.getElementById('net_gw_id').value = obj.net_gw;
				document.getElementById('net_dns_id').value = obj.net_dns;

				$("#main-wifi-signal").empty().append($('<img alt="">').attr('src', getIconPath(obj.rssi)));
			}

			if (val == "system") {
				$("#uptime").text(obj.uptime);
				$("#sw_ver").text(obj.sw_ver);
				$("#sw_variant").text(obj.sw_variant);
				$("#sw_build").text(obj.sw_build);
				document.getElementById('routine_logid').checked = (obj.routine_log == "true");
				$("#status_routine_log").text((obj.routine_log == "true") ? "On" : "Off");
				$("#last_upload_status").text(obj.last_upload_status);
				$("#wifi_mode").text(obj.wifi_mode);
				$("#service_ap_ssid").text(obj.service_ap_ssid);
				$("#sd_status").text(obj.sd_status);
				$("#sd_total").text(obj.sd_total);
				$("#sd_free_p").text(obj.sd_free_p);
				$("#sd_used_p").text(obj.sd_used_p);
				$("#mcu_temp").text(obj.mcu_temp);
				$("#fw_file").text(obj.fw_file);

				var sd_free_prog = document.getElementById("progress_bar_sd_free");
				sd_free_prog.style.width = obj.sd_free_p + "%";
				sd_free_prog.innerHTML = obj.sd_free_p + "%";

				var sd_free_prog = document.getElementById("progress_bar_sd_used");
				sd_free_prog.style.width = obj.sd_used_p + "%";
				sd_free_prog.innerHTML = obj.sd_used_p + "%";

				document.getElementById('mdnsid').value = obj.mdns;
        		document.getElementById('loglevelid').value = obj.log_level;
			}

			if (val == "temp") {
				$("#extsens_stat").text(obj.extsens_stat);
				document.getElementById('extsetsid').checked = obj.extsen_en;
				document.getElementById('temp_unitid').value = obj.exttemp_unit;
				$("#ext_temp").text(obj.ext_temp);
				$("#ext_hum").text(obj.ext_hum);
			}
		},
		error: function(html) {
			toast("Settings could not be loaded");
		}
	});
}

/* colour of the slider up to its value */
function sliderFill(range) {
	var percent = (+range.max > +range.min) ? (range.value - range.min) / (range.max - range.min) * 100 : 0;
	range.style.background = "linear-gradient(to right, #FA6831 " + percent + "%, #d3d3d3 " + percent + "%)";
}

function sliderCheck() {
	document.querySelectorAll(".slider").forEach(sliderFill);
}

function getIconPath(rssi) {
	let path;
	if (rssi == 0) {
		path = 'wifi-icon-0.svg';
	} else if (rssi <= -70) {
		path = 'wifi-icon-1.svg';
	} else if (rssi > -70 && rssi <= -60) {
		path = 'wifi-icon-2.svg';
	} else if (rssi > -60 && rssi <= -50) {
		path = 'wifi-icon-3.svg';
	} else {
		path = 'wifi-icon-4.svg';
	}
	return path;
}

/* ----- focus, zoom, position ----- */
function afStatus() {
	request('/af_status', function(text) { setText('af_status', text); });
}

function afButton(url) {
	request(url, function(text) {
		setText('af_status', text);
		/* poll the AF status a few times so the focusing -> focused transition is visible */
		var n = 0;
		var t = setInterval(function() {
			afStatus();
			if (++n >= 5) {
				clearInterval(t);
				requestPhoto(0);
			}
		}, 500);
	});
}

function zoomApply(txt) {
	var p = txt.split(',');
	var v = parseInt(p[0]) || 100;
	var mx = parseInt(p[1]) || 400;
	var s = document.getElementById('zoomid');
	if (s) {
		s.max = mx;
		if (v > mx) { v = mx; }
		s.value = v;
	}
	var l = document.getElementById('zoom_val');
	if (l) { l.innerText = (v / 100).toFixed(1) + 'x (max ' + (mx / 100).toFixed(1) + 'x)'; }
	sliderCheck();
	ptZoom = v;
	ptUpdateSize();
}

var ptZoom = 100, ptPan = 50, ptTilt = 50, ptTimer = null, ptDragInit = false;

function ptUpdateSize() {
	var f = document.getElementById('pt_frame'), c = document.getElementById('pt_crop');
	if (!f || !c) { return; }
	var fw = f.clientWidth || 200, fh = f.clientHeight || 150;
	c.style.width = (fw * 100 / ptZoom) + 'px';
	c.style.height = (fh * 100 / ptZoom) + 'px';
	c.style.cursor = (ptZoom > 100) ? 'move' : 'default';
	c.style.opacity = (ptZoom > 100) ? '1' : '0.4';
	document.getElementById('pt_hint').innerText = (ptZoom > 100) ? 'Drag the frame to choose the visible part.' : 'Zoom in first, then drag the frame to choose the visible part.';
	ptPlace();
}

function ptPlace() {
	var f = document.getElementById('pt_frame'), c = document.getElementById('pt_crop');
	if (!f || !c) { return; }
	var fw = f.clientWidth || 200, fh = f.clientHeight || 150, cw = c.offsetWidth, ch = c.offsetHeight;
	c.style.left = ((fw - cw) * ptPan / 100) + 'px';
	c.style.top = ((fh - ch) * ptTilt / 100) + 'px';
}

function ptSend() {
	if (ptTimer) { return; }
	ptTimer = setTimeout(function() {
		ptTimer = null;
		var x = new XMLHttpRequest();
		x.open('GET', '/pantilt?pan=' + ptPan + '&tilt=' + ptTilt, true);
		x.send();
	}, 150);
}

function ptCommit() {
	var x = new XMLHttpRequest();
	x.onload = function() { requestPhoto(0); };
	x.open('GET', '/pantilt?pan=' + ptPan + '&tilt=' + ptTilt + '&save=1', true);
	x.send();
}

function ptInit() {
	var f = document.getElementById('pt_frame'), c = document.getElementById('pt_crop');
	if (!f || !c) { return; }
	ptUpdateSize();
	/* load the persisted pan/tilt so the box reflects the saved position */
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4 && xhr.status == 200) {
			var q = xhr.responseText.split(',');
			var pp = parseInt(q[0]), tt = parseInt(q[1]);
			if (!isNaN(pp)) { ptPan = pp; }
			if (!isNaN(tt)) { ptTilt = tt; }
			ptPlace();
		}
	};
	xhr.open('GET', '/pantilt', true);
	xhr.send();
	if (ptDragInit) { return; }
	ptDragInit = true;
	var drag = false, sx, sy, ox, oy;
	function pos(e) { var t = (e.touches && e.touches[0]) ? e.touches[0] : e; return { x: t.clientX, y: t.clientY }; }
	function down(e) { if (ptZoom <= 100) { return; } drag = true; var p = pos(e); sx = p.x; sy = p.y; ox = c.offsetLeft; oy = c.offsetTop; e.preventDefault(); }
	function move(e) {
		if (!drag) { return; }
		var p = pos(e), fw = f.clientWidth, fh = f.clientHeight, cw = c.offsetWidth, ch = c.offsetHeight;
		var nx = ox + (p.x - sx), ny = oy + (p.y - sy);
		nx = Math.max(0, Math.min(fw - cw, nx)); ny = Math.max(0, Math.min(fh - ch, ny));
		c.style.left = nx + 'px'; c.style.top = ny + 'px';
		ptPan = (fw - cw > 0) ? Math.round(nx * 100 / (fw - cw)) : 50;
		ptTilt = (fh - ch > 0) ? Math.round(ny * 100 / (fh - ch)) : 50;
		ptSend(); e.preventDefault();
	}
	function up() { if (!drag) { return; } drag = false; ptCommit(); }
	c.addEventListener('mousedown', down);
	document.addEventListener('mousemove', move);
	document.addEventListener('mouseup', up);
	c.addEventListener('touchstart', down, { passive: false });
	document.addEventListener('touchmove', move, { passive: false });
	document.addEventListener('touchend', up);
}

function setZoom(v) {
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4 && xhr.status == 200) { zoomApply(xhr.responseText); requestPhoto(0); }
	};
	xhr.open('GET', '/zoom?level=' + v, true);
	xhr.send();
}

function zoomInit() {
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4 && xhr.status == 200) { zoomApply(xhr.responseText); }
	};
	xhr.open('GET', '/zoom', true);
	xhr.send();
}

function lockExposure() {
	var s = document.getElementById('lock_exposure_status');
	if (s) { s.innerText = ' working...'; }
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4) {
			if (s) { s.innerText = ' ' + xhr.responseText; }
		}
	};
	xhr.open('GET', '/lock_exposure', true);
	xhr.send();
}

function camSave() {
	var s = document.getElementById('cam_preset_status');
	if (s) { s.innerText = ' saving...'; }
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4) { if (s) { s.innerText = ' ' + xhr.responseText; } }
	};
	xhr.open('GET', '/cam_save', true);
	xhr.send();
}

function camLoad() {
	var s = document.getElementById('cam_preset_status');
	if (s) { s.innerText = ' loading...'; }
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4) {
			if (s) { s.innerText = ' ' + xhr.responseText; }
			if (xhr.status == 200) { get_data('config'); requestPhoto(0); }
		}
	};
	xhr.open('GET', '/cam_load', true);
	xhr.send();
}

/* ----- wifi page ----- */
function setWifi(val_ssid, val_pass) {
	request("wifi_cfg?wifi_ssid=" +  encodeURIComponent(val_ssid) + "&wifi_pass=" + encodeURIComponent(val_pass), function(text) {
		toast(text);
		get_data("wifi");
	});
}

function setWifiNet(val_ip, val_mask, val_gw, val_dns) {	
	request("wifi_net_cfg?ip=" +  encodeURIComponent(val_ip) + "&mask=" + encodeURIComponent(val_mask) + "&gw=" + encodeURIComponent(val_gw) + "&dns=" + encodeURIComponent(val_dns), function(text) {
		toast(text);
		get_data("wifi");
	});
}

function setWPA2EAP(val_identity, val_user, val_pass) {	
	request("wifi_wpa2_eap?identity=" + encodeURIComponent(val_identity) + "&user=" +  encodeURIComponent(val_user) + "&pass=" + encodeURIComponent(val_pass), function(text) {
		toast(text);
		get_data("wifi");
	});
}

function scanWifi() {
	request("wifi_scan?", function(text) {
		toast(text);
		setTimeout(GetDataAndPrintTableWiFi, 8000);
	});
}

function GetDataAndPrintTableWiFi() {
	$("#wifi_ntw").find("tr:gt(0)").remove();
	$.ajax({
		url: 'json_wifi',
		type: 'GET',
		timeout: 15000,
		dataType: 'json',
		data: {},

		success: function(data) {
			for (var i = 0; i < data.length; i++) {
				const IconName = "wifi-icon-" + i;
				var row = $('<tr><td></td><td><div id="' + IconName + '" style="display: flex; align-items: center;"></div></td><td></td><td></td></tr>');
				/* text(): name of a foreign network must not be used as HTML */
				row.children().eq(0).text(data[i].ssid);
				row.children().eq(2).text(data[i].channel);
				row.children().eq(3).text(data[i].encryption);
				$('#wifi_ntw').append(row);

				if (!document.querySelector('#' + IconName + ' img')) {
					var img = document.createElement('img');
					img.src = getIconPath(data[i].rssi);
					document.getElementById(IconName).prepend(img);
					document.getElementById(IconName).append(data[i].rssi_percentage);
					document.getElementById(IconName).append("% / ");
					document.getElementById(IconName).append(data[i].rssi);
					document.getElementById(IconName).append("dBm");
				}
			}
		},
		error: function(jqXHR, textStatus, errorThrown) {
			console.log('Error:' + textStatus + '-' + errorThrown);
		}
	});
}

/* ----- auth page ----- */
function setAuth(val_name, val_pass) {
	request("basicauth_cfg?" + "auth_username=" + encodeURIComponent(val_name) + "&auth_password=" + encodeURIComponent(val_pass), function(text) {
		toast(text);
		get_data("auth");
	});
}

function togglePasswordVisibility() {
	var hidden = (document.getElementById("auth_password").type == "password");
	["auth_password", "auth_password_confirm"].forEach(function(id) { document.getElementById(id).type = hidden ? "text" : "password"; });
	["eye-icon", "eye-icon-confirm"].forEach(function(id) {
		document.getElementById(id).src = hidden ? "eye-slash.svg" : "eye.svg";
		document.getElementById(id).alt = hidden ? "Hide Password" : "Show Password";
	});
}

function validatePasswords() {
    if (!document.getElementById("auth_password")) { return; }
    var password = document.getElementById("auth_password").value;
    var confirmPassword = document.getElementById("auth_password_confirm").value;
    var saveButton = document.querySelector(".btn_save_a");
    var passwordStatus = document.getElementById("pass_match");

    if (password === confirmPassword) {
        passwordStatus.innerHTML = "✔️";
        saveButton.disabled = false;
    } else {
        passwordStatus.innerHTML = "❌";
        saveButton.disabled = true;
    }
}

/* ----- system page ----- */
var uploadingFirmware = false;
var FileSize = 0;
/* request for the update (upload of the file or start of the cloud update) is finished. Before that, the update is not done */
var updateRequestDone = false;

function sdFormat() {
	if (!confirm("Reformat the SD card to FAT32?\n\nThis ERASES ALL FILES on the card. Use it only to recover a corrupt/unreadable card.")) { return; }
	var s = document.getElementById('sd_format_status');
	if (s) { s.innerText = ' working...'; }
	var xhr = new XMLHttpRequest();
	xhr.onreadystatechange = function() {
		if (xhr.readyState == 4) {
			if (s) { s.innerText = ' ' + xhr.responseText; }
		}
	};
	xhr.open('POST', '/sd_format', true);
	xhr.setRequestHeader('Content-Type', 'application/x-www-form-urlencoded');
	xhr.send('confirm=yes');
}

function fwFileChanged() {
	var inp = document.getElementById('firmwareInput');
	var btn = document.getElementById('fwUpdateBtn');
	var ok = inp && inp.files && inp.files.length > 0 && /\.bin$/i.test(inp.files[0].name);
	if (btn) { btn.disabled = !ok; }
}

function uploadFile() {
	const firmwareInput = document.getElementById('firmwareInput');
	const file = firmwareInput.files[0];
	if (!file || !/\.bin$/i.test(file.name)) { alert('Select a valid .bin firmware file first.'); return; }
	const statusDiv = document.getElementById('status');
	FileSize = file.size;
	SetFirmwareSize(file.size);

	if (file) {
		statusDiv.innerText = 'Updating...';
		const formData = new FormData();
		formData.append('firmware', file);
		updateRequestDone = false;
		uploadingFirmware = true;

		fetch('/upload', {
				method: 'POST',
				body: formData,
			})
			.then((response) => {
				updateRequestDone = true;
				if (response.ok) {
					response.text().then((data) => {
						const jsonData = JSON.parse(data);
						updateProgress();
						uploadingFirmware = false;
						if (jsonData.errorMessage) {
							alert(`Error message: ${jsonData.errorMessage}`);
						}
					});
				} else {
					uploadingFirmware = false;
					response.text().then((errorMessage) => {
						alert(`Error message: ${errorMessage}`);
					});
				}
			})
			.catch((error) => {
				console.error('Error:', error);
				updateRequestDone = true;
				uploadingFirmware = false;
			});
	} else {
		statusDiv.innerText = 'No file selected';
	}
}

function SetFirmwareSize(val) {
	var xmlHttp = new XMLHttpRequest();
	xmlHttp.open("GET", "set_firmware_size?size=" + val, false);
	xmlHttp.send(null);
}

function updateProgress() {
	if (!uploadingFirmware) {
		return;
	}

	fetch('/UpdateProcessing', {
			method: 'GET',
		})
		.then((response) => {
			if (response.ok) {
				return response.json();
			} else {
				throw new Error('Failed to fetch progress');
			}
		})
		.then((data) => {
			const statusDiv = document.getElementById('status');
			var progressBar = document.getElementById("myProgressBar");
			/* another tab is open */
			if (!statusDiv || !progressBar) { return; }
			progressBar.style.width = data.processed_percent + "%";
			progressBar.innerHTML = data.processed_percent + "%";

			statusDiv.innerText = data.message;
			/* the upload of the file can start later than the first check of the status */
			uploadingFirmware = (data.updating || !updateRequestDone);
			if (data.updating == false && updateRequestDone && !updateCompleted) {
				alert('Operation done. Please reboot MCU.');
				uploadingFirmware = false;
				updateCompleted = true;
				clearInterval(updateInterval);
			}
		})
		.catch((error) => {
			console.error('Error:', error);
			var progressBar = document.getElementById("myProgressBar");
			if (progressBar) { progressBar.innerHTML = "Error"; }
			clearInterval(updateInterval);
		});
}
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char license_html[] PROGMEM = R"rawliteral(
<p>The software for device falls under the <a href="https://www.gnu.org/licenses/gpl-3.0.html" target="_blank" rel="noopener">GPL-3.0 license terms</a>. To read the license terms please visit <a href="https://www.gnu.org/licenses/gpl-3.0.html" target="_blank" rel="noopener">this page</a>.</p>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char gtac_html[] PROGMEM = R"rawliteral(
<p>To read the General Terms and Conditions, please visit <a href="https://www.prusa3d.com/page/general-terms-and-conditions_231236/" target="_blank" rel="noopener">this page</a>.</p>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char privacypolicy_html[] PROGMEM = R"rawliteral(
<p>To read the Privacy Policy, please visit <a href="https://www.prusa3d.com/en/page/privacy-policy_231258/" target="_blank" rel="noopener">this page</a>.</p>
)rawliteral";

/* ------------------------------------------------------------------------------------------------------------ */
const char cookies_html[] PROGMEM = R"rawliteral(
<p>To read the Cookie policy, please visit <a href="https://www.prusa3d.com/en/page/privacy-policy_231258/" target="_blank" rel="noopener">this page</a>.</p>
)rawliteral";

/* EOF  */

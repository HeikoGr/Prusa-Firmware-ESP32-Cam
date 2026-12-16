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
		/* without the API key the address is only the default value */
		var printer = document.getElementById('printer_link');
		printer.hidden = (p[1] != '1') || !/^[\w.-]+(:\d+)?$/.test(p[0]);
		if (!printer.hidden) { printer.href = 'http://' + p[0] + '/'; }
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

/* settings page into the tab. Its scripts have to be created again, the browser does not run them from innerHTML */
var pageRequest = 0;
function loadPage(url) {
	var id = ++pageRequest;
	var content = document.getElementById('content');
	content.innerHTML = '';
	fetch(url)
		.then(function(r) {
			if (!r.ok) { throw new Error(r.status); }
			return r.text();
		})
		.then(function(html) {
			/* another tab was opened in the meantime */
			if (id != pageRequest) { return; }
			content.innerHTML = html;
			content.querySelectorAll('script').forEach(function(old) {
				var script = document.createElement('script');
				script.textContent = old.textContent;
				old.replaceWith(script);
			});
		})
		.catch(function() {
			if (id == pageRequest) { content.innerText = 'The page could not be loaded. Please try again.'; }
		});
}

function openTab() {
	var name = location.hash.slice(1);
	var page = PAGES[name];
	if (!page && (name != 'timelapse')) { name = 'control'; }
	show('panel_control', name == 'control');
	show('panel_timelapse', name == 'timelapse');
	show('content', !!page);
	document.querySelectorAll('#links a').forEach(function(a) { a.classList.toggle('active', a.hash == '#' + name); });
	dataPage = page ? page[1] : '';
	pageRequest++;
	/* narrow screen: the open tab can be outside of the visible part of the bar */
	var active = document.querySelector('#links .active');
	if (active) { active.parentNode.scrollLeft = active.offsetLeft - 60; }
	if (page) {
		loadPage(page[0]);
	} else if (name == 'control') {
		ptUpdateSize();
	}
}

document.addEventListener('DOMContentLoaded', function() {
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
/* elements of another page are missing */
function setValue(id, text) {
	var e = document.getElementById(id);
	if (e) { e.textContent = text; }
}

function kb(bytes) {
	return Math.round(bytes / 1024) + ' KB';
}

function getJson(url, timeout, ok, failed) {
	var abort = new AbortController();
	var timer = setTimeout(function() { abort.abort(); }, timeout);
	fetch(url, { cache: 'no-store', signal: abort.signal })
		.then(function(r) {
			if (!r.ok) { throw new Error(r.status); }
			return r.json();
		})
		.then(function(data) { return { data: data }; }, function() { return null; })
		.then(function(result) {
			clearTimeout(timer);
			if (result) { ok(result.data); } else { failed(); }
		});
}

function wifiIcon(rssi) {
	var img = document.createElement('img');
	img.alt = '';
	img.src = getIconPath(rssi);
	return img;
}

function get_data(val) {
	getJson('json_input', 5000, function(obj) {
		document.getElementById('light_icon').src = (obj.led == "true") ? 'light-on-icon.svg' : 'light-off-icon.svg';
		document.title = obj.mdns;
		
		/* another tab was opened in the meantime */
		if (val && val != dataPage) { return; }

		if (val == "config") {
			setValue('fingerprint', obj.fingerprint);
			document.getElementById('tokenid').value = obj.token;
			document.getElementById('refreshid').value = obj.refreshInterval;
			document.getElementById('photo_qualityid').value = obj.photoquality;
			setValue('camera_name', obj.camera_name ? "(" + obj.camera_name + ")" : "");
			document.getElementById('framesizeid').value = obj.framesize;
			document.querySelectorAll('#framesizeid option').forEach(function(o) { o.hidden = o.disabled = !(obj.framesizes & (1 << o.value)); });
			/* not bigger than the photo */
			document.querySelectorAll('#live_sizeid option').forEach(function(o) { o.hidden = o.disabled = (o.value != 255) && ((o.value == obj.framesize) || !(obj.live_sizes & (1 << o.value))); });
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
			setValue('status_hmirror', (obj.hmirror == "true") ? "On" : "Off");
			setValue('status_vflip', (obj.vflip == "true") ? "On" : "Off");
			setValue('status_lensc', (obj.lensc == "true") ? "On" : "Off");
			setValue('status_exposure_ctrl', (obj.exposure_ctrl == "true") ? "On" : "Off");
			setValue('status_awb', (obj.awb == "true") ? "On" : "Off");
			setValue('status_awb_gain', (obj.awb_gain == "true") ? "On" : "Off");
			setValue('status_led', (obj.led == "true") ? "On" : "Off");
			setValue('status_flash', (obj.flash == "true") ? "On" : "Off");
			setValue('status_bpc', (obj.bpc == "true") ? "On" : "Off");
			setValue('status_wpc', (obj.wpc == "true") ? "On" : "Off");
			setValue('status_raw_gama', (obj.raw_gama == "true") ? "On" : "Off");
			setValue('status_aec2', (obj.aec2 == "true") ? "On" : "Off");
			setValue('status_gain_ctrl', (obj.gain_ctrl == "true") ? "On" : "Off");
			document.querySelectorAll('.cam_full_cfg').forEach(function(e) { e.style.display = (obj.cam_full_cfg == "true") ? '' : 'none'; });
			sliderCheck();
		}

		if (val == "auth") {
			document.getElementById('authid').checked = obj.auth;
			setValue('status_auth', (obj.auth == "true") ? "On" : "Off");
			document.getElementById('auth_username').value = obj.auth_username;
		}

		if (val == "wifi") {
			document.getElementById('serviceapid').checked = obj.serviceap;
			setValue('status_serviceap', (obj.serviceap == "true") ? "On" : "Off");
			document.getElementById('wpa2_eapid').checked = (obj.wpa2_eap == "true");
			setValue('status_wpa2_eap', (obj.wpa2_eap == "true") ? "On" : "Off");
			document.getElementById('wpa2_eap_identity_id').value = obj.wpa2_eap_identity;
			document.getElementById('wpa2_eap_user_id').value = obj.wpa2_eap_user;
			setValue('ssid', obj.ssid);
			setValue('rssi', obj.rssi);
			setValue('rssi_percentage', obj.rssi_percentage);
			setValue('ip', obj.ip);
			setValue('mdns', obj.mdns);
			setValue('wifi_network_status', obj.wifi_network_status);
			document.getElementById('ipcfgid').value = obj.ip_cfg;
			document.getElementById('net_ip_id').value = obj.net_ip;
			document.getElementById('net_mask_id').value = obj.net_mask;
			document.getElementById('net_gw_id').value = obj.net_gw;
			document.getElementById('net_dns_id').value = obj.net_dns;

			document.getElementById('main-wifi-signal').replaceChildren(wifiIcon(obj.rssi));
		}

		if (val == "system") {
			setValue('uptime', obj.uptime);
			setValue('sw_ver', obj.sw_ver);
			setValue('sw_variant', obj.sw_variant);
			setValue('sw_build', obj.sw_build);
			document.getElementById('routine_logid').checked = (obj.routine_log == "true");
			setValue('status_routine_log', (obj.routine_log == "true") ? "On" : "Off");
			setValue('last_upload_status', obj.last_upload_status);
			setValue('wifi_mode', obj.wifi_mode);
			setValue('service_ap_ssid', obj.service_ap_ssid);
			setValue('sd_status', obj.sd_status);
			setValue('sd_total', obj.sd_total);
			setValue('sd_free_p', obj.sd_free_p);
			setValue('sd_used_p', obj.sd_used_p);
			setValue('mcu_temp', obj.mcu_temp);
			setValue('mem_free', kb(obj.ram_free) + ' free, lowest ' + kb(obj.ram_min) + ', largest block ' + kb(obj.ram_block));
			setValue('psram_free', kb(obj.psram_free) + ' free');
			setValue('fw_file', obj.fw_file);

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
			setValue('extsens_stat', obj.extsens_stat);
			document.getElementById('extsetsid').checked = obj.extsen_en;
			document.getElementById('temp_unitid').value = obj.exttemp_unit;
			setValue('ext_temp', obj.ext_temp);
			setValue('ext_hum', obj.ext_hum);
		}
	}, function() {
		toast("Settings could not be loaded");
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
	var table = document.getElementById('wifi_ntw');
	if (!table) { return; }
	while (table.rows.length > 1) { table.deleteRow(1); }
	getJson('json_wifi', 15000, function(data) {
		/* started twice, or another tab is open */
		while (table.rows.length > 1) { table.deleteRow(1); }
		data.forEach(function(net) {
			var row = table.insertRow();
			/* textContent: name of a foreign network must not be used as HTML */
			row.insertCell().textContent = net.ssid;
			var signal = document.createElement('div');
			signal.style.cssText = 'display: flex; align-items: center;';
			signal.append(wifiIcon(net.rssi), net.rssi_percentage + '% / ' + net.rssi + 'dBm');
			row.insertCell().append(signal);
			row.insertCell().textContent = net.channel;
			row.insertCell().textContent = net.encryption;
		});
	}, function() {
		toast('Wi-Fi networks could not be loaded');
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

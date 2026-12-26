/*
 * Prusa Connect ESP32 cam - web UI
 *
 * No dependencies; everything is served from the ESP32 flash and works offline.
 * The HTML describes the behaviour with data attributes, this file only interprets them:
 *
 *   data-bind="key"   show the value of json_input[key] (checkbox state, input/select value or text)
 *   data-on="key"     show "On" / "Off" for json_input[key]
 *   data-bar="key"    progress bar, json_input[key] is a percentage
 *   data-mb="key"     show a size, json_input[key] is in MB
 *   data-set="url"    on change send the new value to url + value
 *   data-say          show the firmware response to the user
 *   data-onoff        data-set of a checkbox sends "on" / "off" instead of true / false
 *   data-photo        take a new photo after the change
 *   data-act="name"   on click run ACTIONS[name]
 */
'use strict';

const byId = (id) => document.getElementById(id);
const all = (selector) => document.querySelectorAll(selector);
const isOn = (value) => value === true || value === 'true';   /* firmware sends bool as true/false or "true"/"" */
const notify = (message) => alert(message);                   /* the single place where the user is notified */

/* [B] as "812 B", "46.3 KB", "1.27 GB" */
function formatSize(bytes) {
	const units = ['B', 'KB', 'MB', 'GB'];
	let i = 0;
	while (bytes >= 1024 && i < units.length - 1) {
		bytes /= 1024;
		i++;
	}
	return bytes.toFixed(i == 0 || bytes >= 100 ? 0 : bytes >= 10 ? 1 : 2) + ' ' + units[i];
}

function download(url, name) {
	const link = document.body.appendChild(document.createElement('a'));
	link.href = url;
	link.download = name;
	link.click();
	link.remove();
}

/* ---------- communication with the firmware ---------- */

function getText(url, timeout) {
	if (!timeout) {
		return fetch(url).then((response) => response.text());
	}
	const controller = new AbortController();
	const timer = setTimeout(() => controller.abort(), timeout);
	return fetch(url, { signal: controller.signal })
		.then((response) => response.text())
		.finally(() => clearTimeout(timer));
}

/* read the state of the camera and fill it into everything that is currently on the page */
async function loadData() {
	let data;
	try {
		data = JSON.parse(await getText('json_input', 5000));
	} catch (error) {
		console.log('json_input: timeout or error');
		return;
	}
	const value = (key) => (data[key] == null ? '' : data[key]);

	document.title = data.mdns;
	all('[data-bind]').forEach((el) => {
		if (el.type == 'checkbox') {
			el.checked = isOn(data[el.dataset.bind]);
		} else if (el.matches('input, select')) {
			el.value = value(el.dataset.bind);
		} else {
			el.textContent = value(el.dataset.bind);
		}
	});
	all('[data-on]').forEach((el) => {
		el.textContent = isOn(data[el.dataset.on]) ? 'On' : 'Off';
	});
	all('[data-bar]').forEach((el) => {
		el.style.width = el.textContent = value(el.dataset.bar) + '%';
	});
	all('[data-mb]').forEach((el) => {
		el.textContent = formatSize(Number(value(el.dataset.mb)) * 1024 * 1024);
	});

	/* only the resolutions supported by the camera module, bit N = framesize N */
	all('#framesizeid option').forEach((option) => {
		option.hidden = option.disabled = !(data.framesizes & (1 << option.value));
	});
	/* resolutions of the stream: smaller than the photo, or the same (255) */
	all('#stream_framesizeid option').forEach((option) => {
		option.hidden = option.disabled = (option.value != 255) && (option.value == data.framesize || !(data.stream_framesizes & (1 << option.value)));
	});
	if (byId('stream_framesizeid') && data.stream_framesize == data.framesize) {
		byId('stream_framesizeid').value = 255;
	}
	all('.cam_full_cfg').forEach((row) => {
		row.style.display = isOn(data.cam_full_cfg) ? '' : 'none';
	});
	byId('light-icon').classList.toggle('on', isOn(data.led));
	setIcon('main-wifi-signal', wifiIcon(data.rssi), 19, 12);
	showZoom(data);
	showPrinter(data);
	paintSliders();
}

function setIcon(parentId, src, width, height) {
	const parent = byId(parentId);
	if (!parent) {
		return;
	}
	const img = parent.querySelector('img') || parent.appendChild(document.createElement('img'));
	img.src = src;
	if (width) {
		img.width = width;
		img.height = height;
	}
}

function wifiIcon(rssi) {
	rssi = Number(rssi);
	const level = (rssi == 0) ? 0 : (rssi <= -70) ? 1 : (rssi <= -60) ? 2 : (rssi <= -50) ? 3 : 4;
	return 'wifi-icon-' + level + '.svg';
}

/* send one value to the firmware and refresh the page from its new state */
async function sendValue(el, value) {
	const response = await getText(el.dataset.set + encodeURIComponent(value));
	if (el.hasAttribute('data-say')) {
		notify(response);
	}
	await loadData();
	if (el.hasAttribute('data-photo')) {
		takePhoto();
	}
}

/* ---------- pages ---------- */

async function loadPage(link) {
	const content = byId('content');
	content.innerHTML = await getText(link.getAttribute('href'));
	all('#links a, #botton a').forEach((item) => item.classList.toggle('active', item == link));
	if (byId('wifi_ntw')) {
		setTimeout(loadWifiTable, 500);
	}
	validatePasswords();
	showStatus();
	if (byId('af_status')) {
		getText('af_status').then(setFocusStatus).catch(() => {});
	}
	if (content.querySelector('[data-bind], #zoomid')) {
		await loadData();
	}
}

function paintSlider(slider) {
	const percent = (slider.value - slider.min) / (slider.max - slider.min) * 100;
	slider.style.background = 'linear-gradient(to right, var(--accent) ' + percent + '%, var(--surface3) ' + percent + '%)';
}

function paintSliders() {
	all('.slider').forEach(paintSlider);
}

/* ---------- Wi-Fi page ---------- */

const COPY_ICON = '<svg class="ico" viewBox="0 0 24 24"><path d="M9 9h11v11H9z"/><path d="M5 15H4V4h11v1"/></svg>';

function copyText(text) {
	if (navigator.clipboard) {
		navigator.clipboard.writeText(text).catch(() => {});
		return;
	}
	/* the camera is served over plain http, where the clipboard API is not available */
	const area = document.body.appendChild(document.createElement('textarea'));
	area.style.cssText = 'position: fixed; opacity: 0;';
	area.value = text;
	area.select();
	document.execCommand('copy');
	area.remove();
}

async function loadWifiTable() {
	const table = byId('wifi_ntw');
	if (!table) {
		return;
	}
	while (table.rows.length > 1) {
		table.deleteRow(1);
	}
	let networks;
	try {
		networks = JSON.parse(await getText('json_wifi', 15000));
	} catch (error) {
		console.log('json_wifi: timeout or error');
		return;
	}
	networks.forEach((network, i) => {
		const row = table.insertRow();
		const name = row.insertCell().appendChild(document.createElement('div'));
		const copy = name.appendChild(document.createElement('a'));
		copy.href = '#';
		copy.title = 'Copy the name and use it in the form below';
		copy.dataset.act = 'ssid';
		copy.dataset.ssid = network.ssid;
		copy.innerHTML = COPY_ICON;
		name.appendChild(document.createElement('span')).textContent = network.ssid;
		const signal = row.insertCell().appendChild(document.createElement('div'));
		signal.id = 'wifi-icon-' + i;
		signal.style.cssText = 'display: flex; align-items: center;';
		signal.textContent = network.rssi_percentage + '% / ' + network.rssi + 'dBm';
		const img = signal.insertBefore(document.createElement('img'), signal.firstChild);
		img.src = wifiIcon(network.rssi);
		row.insertCell().textContent = network.channel;
		row.insertCell().textContent = network.encryption;
	});
}

/* ---------- authentication page ---------- */

function validatePasswords() {
	const password = byId('auth_password');
	if (!password) {
		return;
	}
	const match = password.value === byId('auth_password_confirm').value;
	byId('pass_match').classList.toggle('ok', match);   /* tick or cross next to the passwords */
	document.querySelector('.btn_save_a').disabled = !match;
}

/* ---------- firmware update (system page) ---------- */

let updating = false;      /* an update is running, its progress is polled */
let requestDone = false;   /* the request which starts the update has been answered */
let pollTimer = 0;

function setUpdateStatus(text) {
	if (byId('status')) {
		byId('status').innerText = text;
	}
}

function setUpdateProgress(text, width) {
	const bar = byId('myProgressBar');
	if (bar) {
		bar.textContent = text;
		if (width) {
			bar.style.width = width;
		}
	}
}

function startPolling() {
	updating = true;
	clearInterval(pollTimer);
	pollTimer = setInterval(pollUpdate, 800);
}

function stopPolling() {
	updating = false;
	clearInterval(pollTimer);
}

async function pollUpdate() {
	if (!updating) {
		return;
	}
	try {
		const response = await fetch('/UpdateProcessing');
		if (!response.ok) {
			throw new Error('Failed to fetch progress');
		}
		const data = await response.json();
		if (!updating) {
			return;   /* another poll has already finished the update */
		}
		setUpdateProgress(data.processed_percent + '%', data.processed_percent + '%');
		setUpdateStatus(data.message);
		/* the upload of the file can start later than the first check of the status */
		if (!data.updating && requestDone) {
			stopPolling();
			notify('Operation done. Please reboot MCU.');
		}
	} catch (error) {
		console.error('Error:', error);
		setUpdateProgress('Error');
		clearInterval(pollTimer);
	}
}

async function uploadFirmware() {
	const file = byId('firmwareInput').files[0];
	if (!file) {
		setUpdateStatus('No file selected');
		return;
	}
	notify('Started updating...');
	await getText('set_firmware_size?size=' + file.size);
	setUpdateStatus('Updating...');
	requestDone = false;
	startPolling();
	const body = new FormData();
	body.append('firmware', file);
	try {
		const response = await fetch('/upload', { method: 'POST', body: body });
		const text = await response.text();
		requestDone = true;
		if (!response.ok) {
			stopPolling();
			notify('Error message: ' + text);
			return;
		}
		const error = JSON.parse(text).errorMessage;
		pollUpdate();
		if (error) {
			notify('Error message: ' + error);
		}
	} catch (error) {
		console.error('Error:', error);
		requestDone = true;
		stopPolling();
	}
}

/* ---------- logs (system page) ---------- */

async function showLog(el) {
	const reload = byId('log_reload');
	const url = el.dataset.url;
	const text = byId('log_text');
	if (el != reload) {
		reload.dataset.url = url;
		reload.dataset.name = el.dataset.name;
		byId('log_title').textContent = el.textContent;
		text.textContent = 'Loading...';
	}
	byId('log_row').hidden = false;
	let log;
	try {
		log = await getText(url);
	} catch (error) {
		log = 'The camera is not reachable';
	}
	if (reload.dataset.url == url) {   /* another log can be opened meanwhile */
		text.textContent = log || 'The log is empty.';
		text.scrollTop = text.scrollHeight;   /* the newest messages are at the end */
	}
}

/* ---------- files on the microSD card (timelapse page) ---------- */

const fileUrl = (file) => 'sd_get?path=' + encodeURIComponent('/timelapse/' + file);
const selectedFiles = () => {
	const files = [...all('#files_tb tbody input:checked')].map((box) => box.value);
	if (!files.length) {
		byId('files_msg').textContent = 'No files selected';
	}
	return files;
};

/* message: result of the previous action, shown before the count of the files */
async function loadFiles(message) {
	const out = byId('files_msg');
	out.textContent = (message ? message + '. ' : '') + 'Loading...';
	let lines;
	try {
		const response = await fetch('sd_list');
		if (!response.ok) {
			throw new Error('sd_list: ' + response.status);
		}
		lines = (await response.text()).split('\n').filter((line) => line);
	} catch (error) {
		out.textContent = 'The SD card is not available';
		return;
	}
	const body = document.querySelector('#files_tb tbody');
	if (!body) {
		return;   /* another tab was opened meanwhile */
	}
	const more = lines.includes('TRUNC');   /* the list of the firmware has a limit */
	const files = lines.filter((line) => line != 'TRUNC').map((line) => {
		const [name, size] = line.split('\t');
		return { name: name, size: Number(size), video: name.endsWith('.avi') };
	});
	files.sort((a, b) => (b.video - a.video) || (a.name < b.name ? 1 : -1));   /* videos first, the newest at the top */

	byId('files_all').checked = false;
	body.replaceChildren(...files.map((file) => {
		const row = document.createElement('tr');
		const recording = cameraStatus && cameraStatus.tl_rec && file.name == cameraStatus.tl_name;
		const box = row.insertCell().appendChild(document.createElement('input'));
		box.type = 'checkbox';
		box.value = file.name;
		box.disabled = recording;
		box.setAttribute('aria-label', 'Select ' + file.name);
		const cell = row.insertCell();
		if (recording) {
			cell.textContent = file.name + ' (recording)';
		} else {
			const link = cell.appendChild(document.createElement('a'));
			link.href = fileUrl(file.name);
			link.download = file.name.split('/').pop();
			link.textContent = file.name;
		}
		const size = row.insertCell();
		size.textContent = formatSize(file.size);
		size.title = file.size + ' B';
		return row;
	}));
	const total = files.reduce((sum, file) => sum + file.size, 0);
	out.textContent = (message ? message + '. ' : '') + (files.length ? (more ? 'The first ' : '') + files.length + ' file(s), ' + formatSize(total) : 'No files');
}

/* the firmware deletes a limited count of the files in one request */
async function deleteFiles(url, params) {
	let text = '';
	try {
		do {
			byId('files_msg').textContent = (text || 'Deleting') + '...';
			const response = await fetch(url, { method: 'POST', body: new URLSearchParams(params) });
			text = await response.text();
		} while (text.includes('more remain') && byId('files_msg'));
	} catch (error) {
		text = 'The camera is not reachable';
	}
	if (byId('files_msg')) {
		await loadFiles(text);
	}
}

/* ---------- actions of the buttons: data-act="name" ---------- */

const ACTIONS = {
	/* call an action of the firmware: data-url, optional data-confirm="question", data-msg and data-reload="delay in ms" */
	run(el) {
		if (el.dataset.confirm && !confirm(el.dataset.confirm)) {
			return;
		}
		if (el.dataset.msg) {
			notify(el.dataset.msg);
		}
		fetch(el.dataset.url).then((response) => {
			if (response.status == 200 && el.dataset.reload) {
				/* Refresh Snapshot: the photo task captures the photo up to ~1 s after the request */
				setTimeout(() => streaming ? loadData() : location.reload(), Number(el.dataset.reload));
			}
		}).catch(() => {});
	},

	snapshot() {
		const now = new Date(Date.now() - new Date().getTimezoneOffset() * 60000);   /* local time */
		download('saved-photo.jpg', 'snapshot_' + now.toISOString().slice(0, 19).replace('T', '_').replace(/:/g, '-') + '.jpg');
	},

	/* the formatting runs in the background, its state is in json_input */
	async format(el) {
		if (!confirm('Format the microSD card? ALL videos, photos and logs on it are lost.')) {
			return;
		}
		const out = byId('format_msg');
		el.disabled = true;
		try {
			const response = await fetch('sd_format', { method: 'POST', body: new URLSearchParams({ confirm: 'erase' }) });
			out.textContent = await response.text();
			if (response.ok) {
				let state;
				do {
					await new Promise((resolve) => setTimeout(resolve, 2000));
					state = JSON.parse(await getText('json_input', 15000)).sd_status;
				} while (state.startsWith('Formatting'));
				out.textContent = state.startsWith('Card detected') ? 'Done, the card is empty' : 'Failed: ' + state;
			}
		} catch (error) {
			out.textContent = 'The camera is not reachable';
		}
		el.disabled = false;
		await loadData();
	},

	log: showLog,

	logget() {
		const el = byId('log_reload');
		download(el.dataset.url, el.dataset.name);
	},

	logclose() {
		byId('log_row').hidden = true;
	},

	/* show / hide the files on the microSD card */
	files() {
		byId('files').hidden = !byId('files').hidden;
		if (!byId('files').hidden) {
			loadFiles();
		}
	},

	filesload() {
		loadFiles();
	},

	async filesget() {
		const files = selectedFiles();
		for (const file of files) {
			download(fileUrl(file), file.split('/').pop());
			await new Promise((resolve) => setTimeout(resolve, 800));   /* the browser ignores downloads started at once */
		}
	},

	async filesdelete() {
		const files = selectedFiles();
		if (files.length && confirm('Delete ' + files.length + ' file(s)? This cannot be undone.')) {
			await deleteFiles('sd_delete', { confirm: 'yes', files: files.join(',') });
		}
	},

	async filesclear() {
		if (confirm('Delete ALL photos and videos on the microSD card? This cannot be undone.')) {
			await deleteFiles('sd_delete_all', { confirm: 'yes' });
		}
	},

	reload() {
		location.reload();
	},

	/* call an action of the firmware and show its answer next to the button or in data-out="id".
	   data-url, optional data-confirm="question", data-post="body of the POST request" and data-photo */
	async call(el) {
		if (el.dataset.confirm && !confirm(el.dataset.confirm)) {
			return;
		}
		const out = el.dataset.out ? byId(el.dataset.out) : el.nextElementSibling;
		out.textContent = 'working...';
		try {
			const response = await fetch(el.dataset.url, el.dataset.post ? { method: 'POST', body: new URLSearchParams(el.dataset.post) } : {});
			out.textContent = await response.text();
			if (response.ok && el.hasAttribute('data-photo')) {
				takePhoto();
			}
		} catch (error) {
			out.textContent = 'The camera is not reachable';
		}
		await loadData();
		await pollPhoto();
	},

	/* autofocus: the status is read several times, to see the change from focusing to focused */
	async focus(el) {
		try {
			setFocusStatus(await getText(el.dataset.url));
			for (let i = 0; i < 5; i++) {
				await new Promise((resolve) => setTimeout(resolve, 500));
				setFocusStatus(await getText('af_status'));
			}
		} catch (error) {
			setFocusStatus('The camera is not reachable');
			return;
		}
		takePhoto();
	},

	play: openPlayer,
	closeplayer: closePlayer,

	pause() {
		playTimelapse(!player.paused);
	},

	/* start / stop the stream in place of the photo */
	async stream() {
		if (streaming) {
			stopStream(true);
			return;
		}
		await pollPhoto();
		if (cameraStreams >= streamsMax) {
			notify('The stream is already open in ' + cameraStreams + ' other windows, more are not possible');
			return;
		}
		closePlayer();
		streaming = true;
		streamSeen = false;
		streamStart = Date.now();
		streamId = Math.floor(Math.random() * 4294967294) + 1;
		byId('stream_btn').textContent = 'Stop stream';
		byId('photo_label').textContent = 'Live stream:';
		byId('photo_info').textContent = 'connecting...';
		byId('photo').src = 'stream.mjpg?id=' + streamId;
	},

	/* Save button of a single text field: data-from="id of the input" */
	save(el) {
		return sendValue(el, byId(el.dataset.from).value);
	},

	/* Save button of a form: data-url and data-fields="parameter=id of the input,..." */
	async form(el) {
		const query = el.dataset.fields.split(',').map((field) => {
			const [name, id] = field.split('=');
			return name + '=' + encodeURIComponent(byId(id).value);
		}).join('&');
		notify(await getText(el.dataset.url + '?' + query));
		await loadData();
	},

	collapse(el) {
		const content = el.parentElement.nextElementSibling;
		el.classList.toggle('active');
		content.style.display = (getComputedStyle(content).display == 'block') ? 'none' : 'block';
	},

	/* enlarge the snapshot over the whole window / return it back */
	zoom(el) {
		el.classList.toggle('zoomed');
	},

	/* show / hide the password in the field next to the icon */
	eye(el) {
		const input = el.previousElementSibling;
		const show = input.type == 'password';
		input.type = show ? 'text' : 'password';
		input.classList.toggle('reveal', show);
		el.classList.toggle('on', show);   /* the icon is crossed out while the password is visible */
	},

	/* icon in the list of the networks: copy the name and fill it into the form */
	ssid(el) {
		copyText(el.dataset.ssid);
		byId('wifi_ssid_id').value = el.dataset.ssid;
		byId('wifi_pass_id').focus();
		el.classList.add('done');
		setTimeout(() => el.classList.remove('done'), 1500);
	},

	async scan() {
		notify(await getText('wifi_scan?'));
		await loadData();
		setTimeout(loadWifiTable, 8000);   /* the scan takes several seconds */
	},

	async check() {
		notify('Connecting to server... Please wait several seconds');
		notify(await getText('/check_web_ota_update'));
		await loadData();
	},

	upload: uploadFirmware,

	/* switch between the light and the dark theme and remember the choice in this browser */
	theme() {
		const root = document.documentElement;
		root.dataset.theme = (root.dataset.theme == 'dark') ? 'light' : 'dark';
		try {
			localStorage.theme = root.dataset.theme;
		} catch (error) {}
	},

	async cloud() {
		notify('Started updating from cloud.');
		await getText('web_ota_update?update=true');
		requestDone = true;
		startPolling();
	}
};

/* ---------- events ---------- */

document.addEventListener('click', (event) => {
	const el = event.target.closest('[data-act], a');
	if (!el) {
		return;
	}
	if (el.dataset.act) {
		event.preventDefault();
		ACTIONS[el.dataset.act](el);
	} else if (!el.target && !el.hasAttribute('download')) {
		/* tabs and the pages in the footer are loaded into the content, external links have target="_blank" */
		event.preventDefault();
		loadPage(el);
	}
});

document.addEventListener('keydown', (event) => {
	if (event.key == 'Escape') {
		byId('photo').classList.remove('zoomed');
	}
});

document.addEventListener('change', (event) => {
	const el = event.target;
	if (el.id == 'files_all') {
		all('#files_tb tbody input:not(:disabled)').forEach((box) => {
			box.checked = el.checked;
		});
	}
	if (el.dataset.set) {
		const checked = el.hasAttribute('data-onoff') ? (el.checked ? 'on' : 'off') : el.checked;
		sendValue(el, (el.type == 'checkbox') ? checked : el.value);
	}
});

document.addEventListener('input', (event) => {
	if (event.target.classList.contains('slider')) {
		paintSlider(event.target);
	}
	if (event.target.id == 'zoomid') {
		showZoomText();
	}
	if (event.target.id == 'tl_pos') {
		seekTimelapse(Number(event.target.value));
	}
	if (event.target.type == 'password' || event.target.classList.contains('reveal')) {
		validatePasswords();
	}
});

/* ---------- photo and stream ---------- */

let photoId = 0;            /* photo on the page, 0 = none */
let streaming = false;      /* the stream is shown in place of the photo */
let streamSeen = false;     /* the camera has confirmed the stream */
let streamStart = 0;
let streamId = 0;           /* id of the own stream, stream_stop ends only this one */
let cameraStreams = 0;      /* count of the streams of the camera, here and in other windows */
let streamsMax = 1;         /* maximum count of the streams at the same time */

/* a new photo is shown without reloading the page */
async function pollPhoto() {
	let status;
	try {
		status = JSON.parse(await getText('status', 5000));
	} catch (error) {
		console.log('status: timeout or error');
		return;
	}
	cameraStreams = status.streams || 0;
	streamsMax = status.streams_max || 1;
	cameraStatus = status;
	showStatus();
	const photo = byId('photo');
	if (streaming) {
		if (status.stream) {
			streamSeen = true;
			byId('photo_info').textContent = (photo.naturalWidth ? photo.naturalWidth + 'x' + photo.naturalHeight + ', ' : '') + status.fps + ' fps'
				+ ((status.streams > 1) ? ', ' + status.streams + ' windows' : '');
		} else if (streamSeen || Date.now() - streamStart > 10000) {
			stopStream(false);   /* e.g. restart of the camera, the browser does not report the end of the stream */
		}
	} else if (!player.open && status.photo_id && status.photo_id != photoId) {
		photoId = status.photo_id;
		photo.src = 'saved-photo.jpg?id=' + photoId;
		byId('photo_label').textContent = 'Photo taken:';
		byId('photo_info').textContent = new Date(Date.now() - status.photo_age).toLocaleTimeString();
	}
}

/* back to the photo, the camera takes a new one after the end of the stream */
function stopStream(request) {
	streaming = false;
	photoId = 0;
	byId('stream_btn').textContent = 'Start stream';
	byId('photo').src = 'saved-photo.jpg?t=' + Date.now();
	if (request) {
		getText('stream_stop?id=' + streamId).catch(() => {});   /* Safari does not close the stream with the new address of the image */
	}
	pollPhoto();
}

byId('photo').addEventListener('error', () => {
	if (streaming) {
		stopStream(false);
		notify('The stream is not available');
	} else {
		photoId = 0;   /* the photo is not available during the capture, try it again */
	}
});

async function pollLoop() {
	if (!document.hidden && !updating) {
		await pollPhoto();
	}
	setTimeout(pollLoop, 2000);
}

/* take a new photo, it is shown by pollPhoto(). The stream shows the change by itself */
function takePhoto() {
	if (!streaming) {
		getText('action_capture').catch(() => {});
	}
}

/* ---------- focus, zoom and position ---------- */

const view = { zoom: 100, pan: 50, tilt: 50 };   /* [%], pan and tilt 50 = centre */
let drag = null;        /* the frame of the position is being moved */
let panTimer = 0;

function setFocusStatus(text) {
	if (byId('af_status')) {
		byId('af_status').textContent = text;
	}
}

function showZoomText() {
	const slider = byId('zoomid');
	byId('zoom_val').textContent = (slider.value / 100).toFixed(1) + 'x (max ' + (slider.max / 100).toFixed(1) + 'x)';
}

function showZoom(data) {
	const slider = byId('zoomid');
	if (!slider) {
		return;
	}
	slider.max = data.zoom_max;
	slider.value = data.zoom;
	slider.disabled = data.zoom_max <= 100;
	showZoomText();
	if (!drag) {
		view.zoom = data.zoom;
		view.pan = data.pan;
		view.tilt = data.tilt;
	}
	placeCrop();
}

function placeCrop() {
	const crop = byId('pt_crop');
	const size = 10000 / view.zoom;   /* visible part of the photo [%] */
	const zoomed = view.zoom > 100;
	crop.style.width = crop.style.height = size + '%';
	crop.style.left = (100 - size) * view.pan / 100 + '%';
	crop.style.top = (100 - size) * view.tilt / 100 + '%';
	crop.classList.toggle('on', zoomed);
	byId('pt_hint').textContent = zoomed ? 'Drag the frame to choose the visible part.' : 'Zoom in first, then drag the frame to choose the visible part.';
}

/* the position is saved only at the end of the move (save) */
function sendPosition(save) {
	return getText('pantilt?pan=' + view.pan + '&tilt=' + view.tilt + (save ? '&save=1' : '')).catch(() => {});
}

document.addEventListener('pointerdown', (event) => {
	if (event.target.id == 'pt_crop' && view.zoom > 100) {
		drag = { x: event.clientX, y: event.clientY, pan: view.pan, tilt: view.tilt };
		event.target.setPointerCapture(event.pointerId);
		event.preventDefault();
	}
});

document.addEventListener('pointermove', (event) => {
	if (!drag || !byId('pt_frame')) {
		return;
	}
	const frame = byId('pt_frame').getBoundingClientRect();
	const free = 1 - 100 / view.zoom;   /* part of the frame where the crop can move */
	const limit = (value) => Math.round(Math.max(0, Math.min(100, value)));
	view.pan = limit(drag.pan + (event.clientX - drag.x) / (frame.width * free) * 100);
	view.tilt = limit(drag.tilt + (event.clientY - drag.y) / (frame.height * free) * 100);
	placeCrop();
	if (!panTimer) {
		panTimer = setTimeout(() => {
			panTimer = 0;
			if (drag) {
				sendPosition(false);
			}
		}, 150);
	}
});

['pointerup', 'pointercancel'].forEach((name) => document.addEventListener(name, () => {
	if (drag) {
		drag = null;
		sendPosition(true).then(takePhoto);
	}
}));

/* ---------- timelapse and printer ---------- */

let cameraStatus = null;   /* last answer of /status */

function showPrinter(data) {
	const key = isOn(data.pl_key_set);
	if (byId('pl_key')) {
		byId('pl_key').placeholder = key ? '(saved)' : '(not set)';
	}
	/* without the API key the address is only the default value */
	const link = byId('printer_link');
	link.hidden = !key || !/^[\w.-]+(:\d+)?$/.test(data.pl_ip);
	if (!link.hidden) {
		link.href = 'http://' + data.pl_ip + '/';
	}
}

/* [s] as "2 h 05 min" */
function duration(seconds) {
	const min = Math.round(seconds / 60);
	return (min < 60) ? min + ' min' : Math.floor(min / 60) + ' h ' + String(min % 60).padStart(2, '0') + ' min';
}

/* values of the printer under the photo */
function showPrint(status) {
	const pl = status.pl;
	const job = pl && pl.job;
	byId('print').hidden = !pl;
	byId('print_job').hidden = !job;
	if (!pl) {
		return;
	}
	byId('print_values').textContent = [
		status.printer,
		'nozzle ' + Math.round(pl.nozzle) + '/' + Math.round(pl.nozzle_target) + ' °C',
		'bed ' + Math.round(pl.bed) + '/' + Math.round(pl.bed_target) + ' °C',
		'Z ' + pl.z + ' mm',
		'speed ' + pl.speed + ' %',
		'flow ' + pl.flow + ' %',
		'fans ' + pl.fan_print + ' / ' + pl.fan_hotend + ' rpm'
	].join(' · ');
	if (!job) {
		return;
	}
	const thumb = byId('print_thumb');
	const src = 'pl_thumb?id=' + job.id;
	thumb.hidden = !job.thumb;
	if (job.thumb && thumb.getAttribute('src') != src) {
		thumb.src = src;
	}
	byId('print_name').textContent = job.name || 'Print ' + job.id;
	byId('print_bar').value = job.progress;
	const times = [Math.round(job.progress) + ' %'];
	if (job.remaining >= 0 && status.printer != 'FINISHED' && status.printer != 'STOPPED') {
		times.push(duration(job.remaining) + ' left');
		if (status.printer == 'PRINTING') {
			times.push('done at ' + new Date(Date.now() + job.remaining * 1000).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }));
		}
	}
	if (job.printing >= 0) {
		times.push(duration(job.printing) + ' printed');
	}
	if (job.change_in >= 0) {
		times.push('filament change in ' + duration(job.change_in));
	}
	byId('print_time').textContent = times.join(' · ');
}

/* state from /status on the tabs Focus & zoom and Timelapse */
function showStatus() {
	const status = cameraStatus;
	if (!status) {
		return;
	}
	showPrint(status);
	if (player.open && (!status.tl_play || status.tl_name != player.name)) {
		closePlayer();   /* a new recording has started */
	}
	if (player.open) {
		setPlayerRange(status.tl_play);
	}
	if (byId('af_controls')) {
		byId('af_controls').hidden = !status.af;
		byId('af_none').hidden = status.af;
	}
	if (byId('tl_status')) {
		byId('tl_status').textContent = !status.sd ? 'no SD card' : status.tl_rec ? 'recording, ' + status.tl_frames + ' frames' : 'not recording';
		byId('tl_err').textContent = status.tl_err || '';
		byId('tl_err').hidden = !status.tl_err;
		byId('tl_btn').textContent = status.tl_rec ? 'Stop recording' : 'Start recording';
		byId('tl_btn').dataset.url = status.tl_rec ? 'tl_video?stop' : 'tl_video?start';
		byId('tl_btn').disabled = !status.sd;
		byId('tl_show').textContent = status.tl_rec ? 'Show recording so far' : 'Show last recording';
		byId('tl_show').disabled = !status.tl_play || player.open;
		byId('pl_status').textContent = status.printer || '-';
	}
}

/* ---------- player: frames of the running or last recording in place of the photo ---------- */

const FRAME_TIME = 100;   /* [ms], TIMELAPS_VIDEO_FPS in mcu_cfg.h */
const MAX_FRAMES = 200;   /* longer recordings are played with a bigger step */
const player = { open: false, paused: true, pos: 0, count: 0, name: '', run: 0 };   /* run: a new start, seek or close ends the previous loop */
let seekNext = null;      /* only the last position of the slider is loaded, the camera reads one frame at a time */
let seekBusy = false;

function setPlayerRange(count) {
	player.count = count;
	byId('tl_pos').max = count - 1;
	byId('tl_pos').value = player.pos;
	paintSlider(byId('tl_pos'));
}

async function loadFrame(n) {
	const img = new Image();
	img.src = 'tl_frame?n=' + n + '&f=' + encodeURIComponent(player.name);
	await img.decode();
	return img.src;
}

function showFrame(n, src) {
	player.pos = n;
	byId('photo').src = src;
	byId('photo_info').textContent = (n + 1) + ' / ' + player.count;
	byId('tl_pos').value = n;
	paintSlider(byId('tl_pos'));
}

function setPaused(paused) {
	player.paused = paused;
	byId('tl_pause').textContent = paused ? 'Play' : 'Pause';
}

function openPlayer() {
	if (streaming) {
		stopStream(true);
	}
	player.open = true;
	player.name = cameraStatus.tl_name;
	player.pos = 0;
	byId('player').hidden = false;
	byId('photo_label').textContent = 'Timelapse frame:';
	setPlayerRange(cameraStatus.tl_play);
	showStatus();
	playTimelapse(false);
	byId('photo').scrollIntoView({ block: 'nearest' });
}

function closePlayer() {
	if (!player.open) {
		return;
	}
	player.open = false;
	player.run++;
	byId('player').hidden = true;
	photoId = 0;   /* back to the photo */
	pollPhoto();
}

async function playTimelapse(paused) {
	const run = ++player.run;
	setPaused(paused);
	if (paused) {
		return;
	}
	const step = Math.ceil(player.count / MAX_FRAMES);
	let n = (player.pos >= player.count - 1) ? 0 : player.pos;
	let next = loadFrame(n);
	try {
		while (true) {
			const time = Date.now();
			const src = await next;
			if (run != player.run) {
				return;
			}
			showFrame(n, src);
			if (n >= player.count - 1) {
				setPaused(true);
				return;
			}
			/* the next frame is loaded while this one is shown */
			n = Math.min(n + step, player.count - 1);
			next = loadFrame(n);
			next.catch(() => {});
			await new Promise((resolve) => setTimeout(resolve, Math.max(0, FRAME_TIME - (Date.now() - time))));
			if (run != player.run) {
				return;
			}
		}
	} catch (error) {
		playerError(run);
	}
}

function playerError(run) {
	if (run == player.run) {
		player.run++;
		setPaused(true);
		byId('photo_info').textContent = 'the frame could not be loaded';
	}
}

async function seekTimelapse(n) {
	player.run++;
	player.pos = n;
	setPaused(true);
	seekNext = n;
	if (seekBusy) {
		return;
	}
	seekBusy = true;
	while (seekNext !== null && player.open) {
		const pos = seekNext;
		const run = player.run;
		seekNext = null;
		try {
			const src = await loadFrame(pos);
			if (run == player.run) {
				showFrame(pos, src);
			}
		} catch (error) {
			playerError(run);
		}
	}
	seekBusy = false;
}

/* the tab can be in the address, e.g. /#timelapse */
loadPage([...all('#links a')].find((link) => link.dataset.tab && location.hash == '#' + link.dataset.tab) || document.querySelector('#links a'));
pollLoop();

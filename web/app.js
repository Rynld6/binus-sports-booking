'use strict';
const $ = (s, el = document) => el.querySelector(s);
const esc = v => String(v ?? '').replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const pad = n => String(n).padStart(2, '0');
const time = s => `${pad(s)}:00–${pad(s + 1)}:00`;
const badge = s => `<span class="badge ${esc(String(s).split(' ')[0])}">● ${esc(s)}</span>`;

let token = sessionStorage.getItem('token') || '';
let S = null;          // me, facilities, today
let draft = {};        // pilihan di halaman Create Booking
let idleTimer;

async function api(name, data = {}) {
  let r;
  try {
    r = await (await fetch('/api/' + name, {method:'POST', headers:{'X-Token':token}, body:new URLSearchParams(data).toString()})).json();
  } catch {
    toast('Server tidak merespons. Pastikan booking_web.exe masih berjalan.', true);
    throw new Error('offline');
  }
  if (r.expired) { signOut(r.message); throw new Error('expired'); }
  if (token && name !== 'logout') {
    clearTimeout(idleTimer);
    idleTimer = setTimeout(() => signOut('Sesi berakhir setelah 15 menit tidak aktif.'), 15 * 60 * 1000);
  }
  return r;
}
function toast(msg, bad) {
  const t = $('#toast');
  t.innerHTML = `<div class="${bad ? 'bad' : ''}">${esc(msg)}</div>`;
  clearTimeout(t.timer);
  t.timer = setTimeout(() => t.innerHTML = '', 4500);
}
function signOut(msg) {
  token = ''; S = null; draft = {};
  sessionStorage.removeItem('token');
  clearTimeout(idleTimer);
  $('#modal').innerHTML = '';
  location.hash = '';
  loginPage();
  if (msg) toast(msg, true);
}

/* ---------- komponen ---------- */
const table = (heads, rows) => `<div class="table"><table><thead><tr>${heads.map(h => `<th>${h}</th>`).join('')}</tr></thead>
  <tbody>${rows.length ? rows.join('') : `<tr><td class="empty" colspan="${heads.length}">Tidak ada data.</td></tr>`}</tbody></table></div>`;
const options = (list, sel) => list.map(([v, t]) => `<option value="${esc(v)}" ${v === sel ? 'selected' : ''}>${esc(t)}</option>`).join('');
const facOptions = (sel, all) => options([...(all ? [['', all]] : []), ...S.facilities.map(f => [f.id, `${f.id} — ${f.name}`])], sel);
const field = (label, html, cls = 'grow') => `<div class="${cls}"><label>${label}</label>${html}</div>`;
const input = (name, value = '', type = 'text', extra = '') => `<input name="${name}" aria-label="${name}" type="${type}" value="${esc(value)}" ${extra}>`;
const formData = f => Object.fromEntries(new FormData(f));

function dialog(html, onSubmit) {
  const m = $('#modal');
  m.innerHTML = `<div class="overlay"><form class="dialog">${html}</form></div>`;
  const close = () => m.innerHTML = '';
  m.querySelectorAll('[data-close]').forEach(b => b.onclick = close);
  $('form', m).onsubmit = async e => {
    e.preventDefault();
    const r = await onSubmit(formData(e.target));
    toast(r.message, !r.ok);
    if (r.ok) { close(); render(); }
  };
}
function cancelDialog(b, send) {
  dialog(`<h2 style="color:var(--red)">Cancel Booking</h2>
    <p><b class="mono">${esc(b.id)}</b> · ${esc(b.facilityName)}<br>${esc(b.date)} · ${time(b.slot)}</p>
    ${field('Cancellation Reason', '<textarea name="reason" maxlength="59" placeholder="e.g., Jadwal kelas berubah"></textarea>')}
    <div class="actions"><button type="button" data-close>Keep Booking</button><button class="danger">Confirm Cancellation</button></div>`,
    d => send(b.id, d.reason));
}

/* ---------- login ---------- */
const COURT = `<svg class="court" viewBox="0 0 440 220" aria-label="Lapangan"><rect width="440" height="220" fill="#0a4272"/>
<g fill="none" stroke="#fff" stroke-width="2"><rect x="20" y="20" width="400" height="180"/><path d="M220 20V200M20 60h60v100H20M420 60h-60v100h60"/>
<circle cx="220" cy="110" r="32"/><path d="M20 35c130 0 130 150 0 150M420 35c-130 0-130 150 0 150"/></g><path d="M0 210h440" stroke="#f37021" stroke-width="8"/></svg>`;

function loginPage() {
  $('#root').innerHTML = `<div class="login">
  <section class="hero">
    <div class="brand"><h3 style="color:#fff">BINUS @Malang</h3><small>Sports Facility Booking System</small></div>
    <h1>Reserve Campus<br>Courts with Clarity</h1>
    <p>Book Futsal, Basketball, and Badminton courts at Gedung Olahraga BINUS @Malang in real time—built for students, lecturers, staff, and facility administrators.</p>
    <div id="art">${COURT}</div>
    <div class="chips"><div><b>F01</b>Lapangan Futsal</div><div><b>F02</b>Lapangan Basket</div><div><b>F03</b>Badminton Court</div></div>
    <footer><span>Gedung Olahraga · Operational 06:00–19:00 WIB</span><span>BINUS University Malang</span></footer>
  </section>
  <section class="signin">
    <div class="card demo"><b>Proyek demo mahasiswa, bukan situs resmi BINUS.</b> Jangan masukkan ID atau password asli; pakai tombol Demo Roles. Semua data bisa dilihat dan diubah pengunjung lain.</div>
    <form class="card">
      <h2>Sign In</h2><p class="mute">Masuk dengan akun demo untuk mencoba penjadwalan fasilitas.</p><br>
      ${field('User ID', input('id', '', 'text', 'autocomplete="username"'))}<br>
      ${field('Password', input('password', '', 'password', 'autocomplete="current-password"'))}
      <label style="font-weight:400;margin:8px 0"><input type="checkbox" id="show" style="width:auto"> Tampilkan password</label>
      <button class="primary">Sign In →</button>
      <hr style="border:0;border-top:1px solid var(--line);margin:18px 0 12px">
      <b class="mute">Demo Roles (Quick Fill)</b>
      <div class="roles">
        <button type="button" data-u="2602145890" data-p="pass123">Student</button>
        <button type="button" data-u="D6412" data-p="pass123">Lecturer</button>
        <button type="button" data-u="staff1" data-p="pass123">Staff</button>
        <button type="button" class="adm" data-u="ADM001" data-p="admin123">Administrator</button>
      </div>
    </form>
    <div class="card mute">⏱ For campus account security, your session will automatically log out after <b>15 minutes of inactivity</b>.</div>
  </section></div>`;
  // pakai ilustrasi asli dari Figma kalau file web/court.png tersedia
  const img = new Image();
  img.className = 'court'; img.alt = 'Lapangan';
  img.onload = () => $('#art') && $('#art').replaceChildren(img);
  img.src = '/court.png';
  const f = $('form');
  $('#show').onchange = e => f.password.type = e.target.checked ? 'text' : 'password';
  f.querySelectorAll('[data-u]').forEach(b => b.onclick = () => { f.id.value = b.dataset.u; f.password.value = b.dataset.p; });
  f.querySelector('[name=id]').focus();
  f.onsubmit = async e => {
    e.preventDefault();
    const r = await api('login', formData(f));
    if (!r.ok) return toast(r.message, true);
    token = r.token;
    sessionStorage.setItem('token', token);
    location.hash = '#home';
    render();
  };
}

/* ---------- halaman ---------- */
const USER_NAV = [['availability','Check Availability'],['book','Create Booking'],['history','Booking History'],['cancel','Cancel Booking']];
const ADMIN_NAV = [['accounts','Manage Accounts'],['facilities','Manage Facilities'],['schedule','Operational Schedule & Closures'],['records','Booking Records'],['reports','Daily & Monthly Report'],['availability','Check Availability']];
const isAdmin = () => S.me.role === 'Administrator';
const manageTabs = page => `<div class="tabs">${ADMIN_NAV.slice(0, 4).map(([k, t]) => `<a href="#${k}" class="${k === page ? 'on' : ''}">${t}</a>`).join('')}</div>`;

const PAGES = {
  async home(main) {
    if (isAdmin()) {
      const all = (await api('records', {q:''})).bookings;
      const today = all.filter(b => b.date === S.today);
      const count = s => today.filter(b => b.status === s).length;
      const active = S.facilities.filter(f => f.status === 'Active').length;
      main.innerHTML = `<div class="cards">
        ${[['Active Facilities', active], ["Today's Confirmed", count('Confirmed')], ['Cancelled', count('Cancelled')], ['Completed', count('Completed')]]
          .map(([t, n]) => `<div class="card stat">${t}<b>${n}</b></div>`).join('')}</div>
        <div class="between"><h2>Today's Booking Snapshot</h2><a href="#records"><button class="primary">Manage Records</button></a></div>
        ${table(['Booking ID','User ID','Facility','Slot','Status'], today.map(b => `<tr><td class="mono">${esc(b.id)}</td><td class="mono">${esc(b.userId)}</td><td>${esc(b.facilityName)}</td><td class="mono">${time(b.slot)}</td><td>${badge(b.status)}</td></tr>`))}
        <h2>Facility Health</h2><div class="cards">${S.facilities.map(f => `<div class="card between"><div><span class="mono">${esc(f.id)} · Cap ${f.capacity}</span><h3>${esc(f.name)}</h3></div>${badge(f.status)}</div>`).join('')}</div>`;
      return ['Admin Dashboard', `Daily Operations Overview (${S.today})`];
    }
    const mine = (await api('history')).bookings.slice(0, 3);
    main.innerHTML = `<div class="card between"><div><h2>Welcome, ${esc(S.me.name)}</h2><p>Select a campus sports facility below to inspect hourly availability from 06:00 to 19:00.</p></div>
      <a href="#book"><button class="primary">+ Create Booking</button></a></div>
      <h2>Available Sports Facilities</h2>
      <div class="cards">${S.facilities.map(f => `<div class="card"><div class="between"><span class="mono">${esc(f.id)} · ${esc(f.type)}</span>${badge(f.status)}</div>
        <h3>${esc(f.name)}</h3><p>Capacity: ${f.capacity} players<br>${esc(f.location)}</p><hr style="border:0;border-top:1px solid var(--line)">
        <div class="between"><span class="mute">${f.openToday} slots open today</span><button class="primary small" data-fac="${esc(f.id)}">Check Slots</button></div></div>`).join('')}</div>
      <div class="between"><h2>Your Recent Bookings</h2><a href="#history">View all history</a></div>
      ${table(['Booking ID','Facility','Date','Time Slot','Purpose','Status'], mine.map(b => `<tr><td class="mono">${esc(b.id)}</td><td>${esc(b.facilityName)}</td><td>${esc(b.date)}</td><td class="mono">${time(b.slot)}</td><td>${esc(b.purpose)}</td><td>${badge(b.status)}</td></tr>`))}`;
    main.querySelectorAll('[data-fac]').forEach(b => b.onclick = () => { draft = {facility:b.dataset.fac}; location.hash = '#availability'; });
    return ['Facility Overview', 'BINUS @Malang Sports Facility Portal'];
  },

  async availability(main) {
    const state = {facility: draft.facility || S.facilities[0].id, date: draft.date || S.today};
    main.innerHTML = `<div class="card row">${field('Select Facility', `<select id="f">${facOptions(state.facility)}</select>`)}
      ${field('Date (YYYY-MM-DD)', `<input id="d" type="date" value="${state.date}">`)}
      <div class="legend"><span style="color:var(--green)">Available</span><span style="color:var(--red)">Booked</span><span>Closed</span></div></div>
      <div class="card" id="grid"></div>`;
    const load = async () => {
      const facility = $('#f').value, date = $('#d').value;
      const r = await api('availability', {facility, date});
      if (!$('#grid')) return;
      if (!r.ok) return $('#grid').innerHTML = esc(r.message);
      $('#grid').innerHTML = `<h2>${esc($('#f').selectedOptions[0].text)} · ${esc(date)}</h2>
        <p class="mute">${isAdmin() ? '13 hourly slots (06:00–19:00)' : 'Klik slot hijau untuk membuka form booking.'}</p>
        <div class="slots">${r.slots.map(s => `<button class="slot ${s.status}" data-s="${s.slot}" ${s.status !== 'Available' || isAdmin() ? 'disabled' : ''}><span class="mono">${time(s.slot)}</span><b>${s.status}</b></button>`).join('')}</div>`;
      main.querySelectorAll('[data-s]').forEach(b => b.onclick = () => { draft = {facility, date, slot:+b.dataset.s}; location.hash = '#book'; });
    };
    $('#f').onchange = $('#d').onchange = load;
    await load();
    return ['Check Availability', 'Hourly schedule from 06:00 to 19:00 WIB'];
  },

  async book(main) {
    draft.facility ||= S.facilities[0].id;
    draft.date ||= S.today;
    let last = null;
    const draw = async () => {
      const r = await api('availability', {facility:draft.facility, date:draft.date});
      const slots = r.ok ? r.slots : [];
      if (!slots.some(s => s.slot === draft.slot && s.status === 'Available')) delete draft.slot;
      const f = S.facilities.find(x => x.id === draft.facility);
      main.innerHTML = `<div class="book"><div class="card"><h2>Facility & Slot Selection</h2>
        <div class="step"><label>1. Select Facility</label><div class="pick">${S.facilities.map(x => `<button data-fac="${esc(x.id)}" class="${x.id === draft.facility ? 'on' : ''}">
          <span class="mono">${esc(x.id)}</span> ${badge(x.status)}<h3>${esc(x.name)}</h3><span class="mute">Cap: ${x.capacity} · ${esc(x.location)}</span></button>`).join('')}</div></div>
        <div class="step"><label>2. Booking Date (YYYY-MM-DD)</label><input id="d" type="date" value="${esc(draft.date)}" style="max-width:220px"></div>
        <div class="step"><label>3. Select Time Slot (06:00–19:00 · 1 Hour)</label><div class="slots">${slots.map(s => `<button class="slot ${s.status} ${s.slot === draft.slot ? 'sel' : ''}" data-s="${s.slot}" ${s.status !== 'Available' ? 'disabled' : ''}>
          <span class="mono">${time(s.slot)}</span>${s.slot === draft.slot ? 'Selected' : s.status === 'Available' ? 'Open' : s.status}</button>`).join('')}</div></div>
        <div class="step"><label>4. Purpose</label><input id="p" maxlength="59" value="${esc(draft.purpose || '')}" placeholder="e.g. Team practice"></div>
        <div class="actions"><button id="reset">Reset</button><button class="primary" id="ok" ${draft.slot === undefined ? 'disabled' : ''}>Confirm Booking</button></div></div>
        <div><div class="card"><h2>Booking Summary</h2><dl><dt>Facility</dt><dd>${esc(f.id)} — ${esc(f.name)}</dd><dt>Location</dt><dd>${esc(f.location)}</dd>
          <dt>Selected Date</dt><dd>${esc(draft.date)}</dd><dt>Time Slot</dt><dd>${draft.slot === undefined ? '—' : time(draft.slot)}</dd></dl>
          <p class="mute">Each user can only hold one active booking per time slot.</p></div>
        ${last ? `<br><div class="card"><h2 style="color:var(--green)">✓ Booking Confirmed!</h2><p>Booking ID <b class="mono">${esc(last.id)}</b> has been issued.</p>
          <dl><dt>Facility</dt><dd>${esc(last.facilityName)}</dd><dt>Date</dt><dd>${esc(last.date)}</dd><dt>Time Slot</dt><dd>${time(last.slot)}</dd></dl>
          <a href="#history"><button class="navy">View Booking History →</button></a></div>` : ''}</div></div>`;
      main.querySelectorAll('[data-fac]').forEach(b => b.onclick = () => { draft.facility = b.dataset.fac; draw(); });
      main.querySelectorAll('[data-s]').forEach(b => b.onclick = () => { draft.slot = +b.dataset.s; draw(); });
      $('#d').onchange = e => { draft.date = e.target.value; draw(); };
      $('#p').oninput = e => draft.purpose = e.target.value;
      $('#reset').onclick = () => { draft = {facility:S.facilities[0].id, date:S.today}; last = null; draw(); };
      $('#ok').onclick = async e => {
        e.target.disabled = true;
        const res = await api('book', {facility:draft.facility, date:draft.date, slot:draft.slot, purpose:draft.purpose || ''});
        toast(res.message, !res.ok);
        if (res.ok) { last = res.booking; delete draft.slot; draft.purpose = ''; }
        draw();
      };
    };
    await draw();
    return ['Create Booking', 'Reserve a campus court at Gedung Olahraga'];
  },

  async history(main) {
    main.innerHTML = `<form class="card row">${field('Status', `<select name="status">${options([['','All Statuses'],['Confirmed','Confirmed'],['Cancelled','Cancelled'],['Completed','Completed']])}</select>`)}
      ${field('From Date', input('from', '', 'date'))}${field('To Date', input('to', '', 'date'))}<button type="reset">Reset Filters</button></form><div id="list"></div>`;
    const form = $('form', main);
    const load = async () => {
      const r = await api('history', formData(form));
      if (!$('#list')) return;
      if (!r.ok) return $('#list').innerHTML = `<div class="card">${esc(r.message)}</div>`;
      $('#list').innerHTML = table(['Booking ID','Facility Name','Date','Time Slot','Purpose','Status','Action'], r.bookings.map((b, i) =>
        `<tr><td class="mono">${esc(b.id)}</td><td>${esc(b.facilityName)}</td><td>${esc(b.date)}</td><td class="mono">${time(b.slot)}</td><td>${esc(b.purpose)}</td><td>${badge(b.status)}</td>
         <td>${b.canCancel ? `<button class="soft" data-i="${i}">Cancel</button>` : '—'}</td></tr>`));
      main.querySelectorAll('[data-i]').forEach(x => x.onclick = () => cancelDialog(r.bookings[x.dataset.i], (id, reason) => api('cancel', {id, reason})));
    };
    form.onchange = load;
    form.onreset = () => setTimeout(load);
    await load();
    return ['Booking History & Cancel Booking', 'Sorted by newest date and time slot'];
  },

  async cancel(main) {
    const all = (await api('history', {status:'Confirmed'})).bookings;
    main.innerHTML = `<div class="card row">${field('Search by Booking ID', '<input id="q" placeholder="e.g., BK00001">')}
      <span class="mute">Only Confirmed bookings before their start time can be cancelled.</span></div>
      <h2>Active Confirmed Bookings</h2><div id="list"></div>`;
    const draw = () => {
      const q = $('#q').value.trim().toUpperCase();
      const rows = all.filter(b => b.id.includes(q));
      $('#list').innerHTML = table(['Booking ID','Facility','Date','Time Slot','Purpose','Status','Action'], rows.map((b, i) =>
        `<tr><td class="mono">${esc(b.id)}</td><td>${esc(b.facilityId)} — ${esc(b.facilityName)}</td><td>${esc(b.date)}</td><td class="mono">${time(b.slot)}</td><td>${esc(b.purpose)}</td><td>${badge(b.status)}</td>
         <td><button class="soft" data-i="${i}" ${b.canCancel ? '' : 'disabled'}>Cancel Booking</button>${b.canCancel ? '' : '<div class="mute">Session has already started.</div>'}</td></tr>`));
      main.querySelectorAll('[data-i]').forEach(x => x.onclick = () => cancelDialog(rows[x.dataset.i], (id, reason) => api('cancel', {id, reason})));
    };
    $('#q').oninput = draw;
    draw();
    return ['Cancel Booking', 'Manage and release upcoming confirmed court reservations'];
  },

  async accounts(main) {
    const list = (await api('users')).users;
    main.innerHTML = `${manageTabs('accounts')}<div class="between"><h2>User Accounts</h2><button class="primary" id="add">+ Add User</button></div>
      ${table(['ID','Name','Role','Email','Phone','Unit','Status','Action'], list.map((u, i) =>
        `<tr><td class="mono">${esc(u.id)}</td><td>${esc(u.name)}</td><td>${esc(u.role)}</td><td>${esc(u.email)}</td><td class="mono">${esc(u.phone)}</td><td>${esc(u.unit)}</td><td>${badge(u.status)}</td>
         <td><button class="small" data-i="${i}">Update</button></td></tr>`))}`;
    const open = u => dialog(`<h2>${u ? 'Update User' : 'Add User'}</h2><div class="grid2">
      ${field('BINUSIAN ID', input('id', u?.id, 'text', `maxlength="15" ${u ? 'readonly' : ''}`), '')}
      ${field('Full name', input('name', u?.name, 'text', 'maxlength="47"'), '')}
      ${field('Email', input('email', u?.email, 'email', 'maxlength="47"'), 'full')}
      ${field('Phone', input('phone', u?.phone, 'text', 'maxlength="19"'), '')}
      ${field('Unit', input('unit', u?.unit, 'text', 'maxlength="31"'), '')}
      ${field('Role', `<select name="role">${options(['Student','Lecturer','Staff','Administrator'].map(x => [x, x]), u?.role)}</select>`, '')}
      ${field('Status', `<select name="status">${options([['Active','Active'],['Inactive','Inactive']], u?.status)}</select>`, '')}
      ${u ? '' : field('Initial password', input('password', '', 'password', 'maxlength="31" autocomplete="new-password"'), 'full')}
      </div><div class="actions"><button type="button" data-close>Cancel</button><button class="primary">${u ? 'Save changes' : 'Add user'}</button></div>`,
      d => api('user_save', {...d, mode: u ? 'UPDATE' : 'ADD'}));
    $('#add').onclick = () => open();
    main.querySelectorAll('[data-i]').forEach(b => b.onclick = () => open(list[b.dataset.i]));
    return ['System Management', 'Accounts, Facilities, Operational Schedule & Booking Records'];
  },

  async facilities(main) {
    main.innerHTML = `${manageTabs('facilities')}<div class="between"><h2>Facilities</h2><button class="primary" id="add">+ Add Facility</button></div>
      ${table(['Code','Name','Sport','Capacity','Location','Status','Action'], S.facilities.map((f, i) =>
        `<tr><td class="mono">${esc(f.id)}</td><td>${esc(f.name)}</td><td>${esc(f.type)}</td><td>${f.capacity}</td><td>${esc(f.location)}</td><td>${badge(f.status)}</td><td><button class="small" data-i="${i}">Update</button></td></tr>`))}`;
    const open = f => dialog(`<h2>${f ? 'Update Facility' : 'Add Facility'}</h2><div class="grid2">
      ${field('Facility code', input('id', f?.id, 'text', `maxlength="11" ${f ? 'readonly' : ''}`), '')}
      ${field('Sport', input('type', f?.type, 'text', 'maxlength="19"'), '')}
      ${field('Facility name', input('name', f?.name, 'text', 'maxlength="39"'), 'full')}
      ${field('Capacity', input('capacity', f?.capacity, 'number', 'min="1"'), '')}
      ${field('Status', `<select name="status">${options(['Active','Inactive','Under Maintenance'].map(x => [x, x]), f?.status)}</select>`, '')}
      ${field('Location', input('location', f?.location ?? 'Gedung Olahraga', 'text', 'maxlength="39"'), 'full')}
      </div><div class="actions"><button type="button" data-close>Cancel</button><button class="primary">${f ? 'Save changes' : 'Add facility'}</button></div>`,
      d => api('facility_save', {...d, mode: f ? 'UPDATE' : 'ADD'}));
    $('#add').onclick = () => open();
    main.querySelectorAll('[data-i]').forEach(b => b.onclick = () => open(S.facilities[b.dataset.i]));
    return ['System Management', 'Manage Facilities'];
  },

  async schedule(main) {
    const r = await api('schedule');
    main.innerHTML = `${manageTabs('schedule')}<form class="card"><h2>Operational Schedule & Closures</h2><div class="grid2">
      ${field('Jam buka', input('open', r.open, 'number', 'min="0" max="23"'), '')}${field('Jam tutup', input('close', r.close, 'number', 'min="1" max="24"'), '')}
      ${field('Durasi slot (jam)', input('duration', r.duration, 'number'), '')}${field('Tanggal penutupan (opsional)', input('date', '', 'date'), '')}
      ${field('Cakupan penutupan', `<select name="scope">${options([['ALL','Semua fasilitas'], ...S.facilities.map(f => [f.id, `${f.id} — ${f.name}`])])}</select>`, '')}
      ${field('Alasan', input('reason', '', 'text', 'maxlength="59"'), '')}</div>
      <p class="mute">Catatan: sesuai logika booking.c saat ini, jam buka/tutup hanya disimpan; slot tetap 06:00–19:00. Penutupan tanggal langsung berlaku.</p>
      <div class="actions"><button class="primary">Save Schedule</button></div></form>
      ${table(['Tanggal','Cakupan','Alasan'], r.closures.map(c => `<tr><td>${esc(c.date)}</td><td>${esc(c.facilityId || 'Semua fasilitas')}</td><td>${esc(c.reason)}</td></tr>`))}`;
    $('form', main).onsubmit = async e => {
      e.preventDefault();
      const res = await api('schedule_save', formData(e.target));
      toast(res.message + (res.affected ? ` · ${res.affected} booking terdampak (cek Booking Records)` : ''), !res.ok);
      if (res.ok) render();
    };
    return ['System Management', 'Operational Schedule & Closures'];
  },

  async records(main) {
    main.innerHTML = `${manageTabs('records')}<div class="card">${field('Cari (ID booking, user, fasilitas, tanggal, status)', '<input id="q">')}</div><div id="list"></div>`;
    const load = async () => {
      const list = (await api('records', {q:$('#q').value})).bookings;
      if (!$('#list')) return;
      $('#list').innerHTML = table(['Booking ID','User ID','Facility','Date','Slot','Status','Action'], list.map((b, i) =>
        `<tr><td class="mono">${esc(b.id)}</td><td class="mono">${esc(b.userId)}</td><td>${esc(b.facilityName)}</td><td>${esc(b.date)}</td><td class="mono">${time(b.slot)}</td><td>${badge(b.status)}</td>
         <td style="white-space:nowrap">${b.status === 'Confirmed' ? `<button class="small" data-done="${i}">Complete</button> <button class="soft" data-i="${i}" ${b.canCancel ? '' : 'disabled'}>Cancel</button>` : '—'}</td></tr>`));
      main.querySelectorAll('[data-i]').forEach(x => x.onclick = () => cancelDialog(list[x.dataset.i], (id, reason) => api('record_action', {id, reason, action:'CANCEL'})));
      main.querySelectorAll('[data-done]').forEach(x => x.onclick = async () => {
        const b = list[x.dataset.done];
        if (!confirm(`Tandai ${b.id} sebagai Completed?`)) return;
        const res = await api('record_action', {id:b.id, action:'UPDATE', status:'Completed'});
        toast(res.ok ? `${b.id} → Completed` : res.message, !res.ok);
        load();
      });
    };
    $('#q').oninput = load;
    await load();
    return ['System Management', 'Booking Records'];
  },

  async reports(main) {
    const [y, m] = S.today.split('-');
    main.innerHTML = `<div class="card"><div class="between"><h2>Daily Reservation Report</h2><span class="noprint"><button class="navy" data-pdf>Export PDF</button> <button class="primary" data-csv="daily">Export Excel</button></span></div>
      <form id="fd" class="row">${field('Report Date', input('date', S.today, 'date'))}${field('Facility Filter', `<select name="facility">${facOptions('', 'All Facilities')}</select>`)}</form><br><div id="daily"></div></div>
      <div class="card"><div class="between"><h2>Monthly Utilization Report</h2><span class="noprint"><button class="navy" data-pdf>Export PDF</button> <button class="primary" data-csv="monthly">Export Excel</button></span></div>
      <form id="fm" class="row">${field('Month / Year', input('period', `${y}-${m}`, 'month'))}${field('Operating Days', input('days', 26, 'number', 'min="1" max="31"'))}${field('Facility Filter', `<select name="facility">${facOptions('', 'All Facilities')}</select>`)}</form><br><div id="monthly"></div></div>`;
    const csv = {};
    const daily = async () => {
      const r = await api('report_daily', formData($('#fd')));
      if (!$('#daily')) return;
      if (!r.ok) { csv.daily = null; return $('#daily').textContent = r.message; }
      const rows = r.rows.map(x => [`${x.id} - ${x.name}`, x.confirmed, x.cancelled, x.completed, x.confirmed + x.cancelled + x.completed]);
      csv.daily = [['Facility','Confirmed','Cancelled','Completed','Total'], ...rows];
      $('#daily').innerHTML = table(csv.daily[0], rows.map(x => `<tr>${x.map(c => `<td>${esc(c)}</td>`).join('')}</tr>`));
    };
    const monthly = async () => {
      const d = formData($('#fm'));
      const [year, month] = d.period.split('-');
      const r = await api('report_monthly', {year, month:+month, days:d.days, facility:d.facility});
      if (!$('#monthly')) return;
      if (!r.ok) { csv.monthly = null; return $('#monthly').textContent = r.message; }
      const total = k => r.rows.reduce((n, x) => n + x[k], 0);
      const pct = x => (x.booked / r.available * 100).toFixed(2);
      const max = Math.max(...r.rows.map(x => x.booked));
      csv.monthly = [['Facility','Hours booked','Utilization %','Cancelled'], ...r.rows.map(x => [`${x.id} - ${x.name}`, x.booked, pct(x), x.cancelled])];
      $('#monthly').innerHTML = `<div class="cards">${[['Fasilitas Tersibuk', r.busiestFacility], ['Slot Tersibuk', r.busiestSlot], ['Total Hours Booked', total('booked') + ' hrs'], ['Total Cancellations', total('cancelled')]]
        .map(([t, v]) => `<div class="card">${t}<h2>${esc(v)}</h2></div>`).join('')}</div><h3 style="margin:18px 0 10px">Facility Utilization Percentage</h3>
        ${r.rows.map(x => `<div class="between"><span>${esc(x.id)} — ${esc(x.name)} (${x.booked} / ${r.available} hrs)</span><span class="mono">${pct(x)}%</span></div>
        <div class="bar"><i class="${max && x.booked === max ? 'top1' : ''}" style="width:${Math.min(100, pct(x))}%"></i></div>`).join('')}`;
    };
    $('#fd').onchange = daily;
    $('#fm').onchange = monthly;
    main.querySelectorAll('form').forEach(f => f.onsubmit = e => e.preventDefault());
    main.querySelectorAll('[data-pdf]').forEach(b => b.onclick = () => print());
    main.querySelectorAll('[data-csv]').forEach(b => b.onclick = () => {
      const rows = csv[b.dataset.csv];
      if (!rows) return toast('Belum ada data untuk diekspor.', true);
      const cell = v => `"${String(v).replace(/^[=+\-@]/, "'$&").replace(/"/g, '""')}"`;
      const a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob(['\ufeff' + rows.map(r => r.map(cell).join(',')).join('\r\n')], {type:'text/csv'}));
      a.download = `laporan-${b.dataset.csv}.csv`;
      a.click();
      URL.revokeObjectURL(a.href);
    });
    await Promise.all([daily(), monthly()]);
    return ['Facility Reports & Utilization', 'Daily Reservation Summary & Monthly Utilization Analytics'];
  }
};

/* ---------- router ---------- */
let renderNo = 0;
async function render() {
  if (!token) return loginPage();
  const mine = ++renderNo;
  const state = await api('state');
  if (mine !== renderNo) return;
  S = state;
  const nav = isAdmin() ? ADMIN_NAV : USER_NAV;
  let page = location.hash.slice(1);
  if (!nav.some(n => n[0] === page)) page = 'home';
  $('#root').innerHTML = `<div class="shell"><aside>
    <a class="brand" href="#home" style="color:#fff"><b>BINUS @Malang</b><br><small>${isAdmin() ? 'Admin Console' : 'Sports Booking'}</small></a>
    <nav>${nav.map(([k, t]) => `<a href="#${k}" class="${k === page ? 'on' : ''}">${t}</a>`).join('')}</nav>
    <button id="out">⇥ Logout</button></aside>
    <div style="min-width:0"><header class="top"><div><h2 id="title"></h2><span class="mute" id="sub"></span></div>
    <div class="who"><span class="badge">● Session Active · 15m</span><b class="mono">${esc(S.me.id)}</b><span class="badge">${esc(S.me.role)}</span></div></header>
    <main></main></div></div>`;
  $('#out').onclick = async () => { await api('logout'); signOut(); };
  const main = $('main');
  const [title, sub] = await PAGES[page](main);
  if (mine !== renderNo) return;
  $('#title').textContent = title;
  $('#sub').textContent = sub;
}
addEventListener('hashchange', () => { $('#modal').innerHTML = ''; if (token) render(); });
render();

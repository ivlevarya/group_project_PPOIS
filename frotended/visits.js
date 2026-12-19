const dialog = document.getElementById('visitDialog');
const form = document.getElementById('visitForm');
const doctorForm = document.getElementById('doctorForm');
const visitHistoryDialog = document.getElementById('visitHistoryDialog');
const doctorDialog = document.getElementById('doctorDialog');
const doctorFilter = document.getElementById('doctorFilter');
const pageError = document.getElementById('pageError');
const pageColumns = document.querySelector('.page-columns');
const visitError = document.getElementById('visitError');
const doctorError = document.getElementById('doctorError');
let state;
let profileKey;
let loading;
const profileData = new Map();
const pendingFavorites = new Set();
const visitUpdates = 'BroadcastChannel' in window ? new BroadcastChannel('medspace-visits') : null;
let editingId = null;
let editingProfileId = null;
let editingDoctorId = null;
let editingDoctorProfileId = null;
let returnToHistory = false;
let midnightTimer;

async function api(path, options = {}) {
  const response = await fetch(path, { cache: 'no-store', ...options });
  if (response.status === 401) location.replace('/#login');
  if (!response.ok) throw new Error('Doctors and visits request failed');
  return response.status === 204 ? null : response.json();
}

function profilePreferences() {
  try { return JSON.parse(localStorage.getItem(profileKey)) || {}; }
  catch { return {}; }
}

function profileFromPatient(patient) {
  const [first = '', ...last] = patient.name.trim().split(/\s+/);
  return {
    id: `patient-${patient.id}`, patientId: patient.id, isSelf: patient.is_self,
    first: patient.first_name ?? first, last: patient.last_name ?? last.join(' '),
    middle: patient.middle_name ?? '', age: patient.age,
    height: patient.height_cm, weight: patient.weight_kg
  };
}

function activeProfile() {
  return state.profiles.find(profile => profile.id === state.activeId);
}

function pathFor(profileId, collection, id = null) {
  const profile = state.profiles.find(item => item.id === profileId);
  const base = `/patients/${profile.patientId}/${collection}`;
  return id === null ? base : `${base}/${id}`;
}

function fromVisit(row) {
  return { id: String(row.id), name: row.title, doctor: row.doctor_name, date: row.date, note: row.note };
}

function fromDoctor(row) {
  return {
    id: String(row.id), name: row.full_name, favorite: row.is_favorite,
    specialty: row.specialty, workplace: row.workplace, contacts: row.contacts
  };
}

function toDoctor(doctor) {
  return {
    full_name: doctor.name, specialty: doctor.specialty, workplace: doctor.workplace,
    contacts: doctor.contacts, is_favorite: doctor.favorite
  };
}

function esc(value) {
  return String(value ?? '').replace(/[&<>"']/g, char =>
    ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[char]));
}

function fullName(profile) {
  return [profile.last, profile.first, profile.middle].filter(Boolean).join(' ');
}

function initials(profile) {
  return ((profile.last || '?')[0] + (profile.first || '').charAt(0)).toUpperCase();
}

function profileStat(value) {
  return value === null || value === undefined || value === '' ? '—' : esc(value);
}

function renderProfiles() {
  const active = activeProfile();
  const others = state.profiles.filter(profile => profile.id !== active.id);
  const miniButton = (profile, activeClass = '') => `
    <button type="button" class="mini-avatar${activeClass}" data-profile-id="${esc(profile.id)}"
      title="${esc(fullName(profile))}" aria-label="${esc(fullName(profile))}">${esc(initials(profile))}</button>`;

  document.getElementById('ppMini').innerHTML =
    miniButton(active, ' active') + others.map(profile => miniButton(profile)).join('');

  document.getElementById('ppFull').innerHTML = `
    <div class="pp-card">
      <div class="pp-avatar">${esc(initials(active))}</div>
      <div class="pp-name">${esc(fullName(active))}</div>
      <div class="pp-stats">
        <div class="pp-stat"><span>Возраст</span><b>${profileStat(active.age)}</b></div>
        <div class="pp-stat"><span>Рост</span><b>${profileStat(active.height)}</b></div>
        <div class="pp-stat"><span>Вес</span><b>${profileStat(active.weight)}</b></div>
      </div>
    </div>
    <div class="pp-label">Профили семьи</div>
    <div class="pp-list">
      ${others.map(profile => `
        <button type="button" class="pp-item" data-profile-id="${esc(profile.id)}">
          <span class="mini-avatar">${esc(initials(profile))}</span>
          <span>${esc([profile.last, profile.first].filter(Boolean).join(' '))}</span>
        </button>`).join('')}
    </div>
    <p class="pp-note">Добавление профилей доступно на главной странице</p>`;
}

function sortedVisits() {
  return (profileData.get(state.activeId)?.visits ?? []).slice().sort((a, b) => Number(b.id) - Number(a.id));
}

function todayDate() {
  const now = new Date();
  return `${now.getFullYear()}-${String(now.getMonth() + 1).padStart(2, '0')}-${String(now.getDate()).padStart(2, '0')}`;
}

function isPastVisit(visit, today) {
  return typeof visit.date === 'string' && /^\d{4}-\d{2}-\d{2}$/.test(visit.date) && visit.date < today;
}

function visitDetails(visit) {
  return `
    <div class="visit-name">${esc(visit.name)}</div>
    ${visit.doctor ? `<div class="visit-doctor">Врач: ${esc(visit.doctor)}</div>` : ''}
    ${visit.date ? `<div class="visit-date">Дата приёма: <time datetime="${esc(visit.date)}">${esc(visit.date.split('-').reverse().join('.'))}</time></div>` : ''}
    ${visit.note ? `<div class="visit-note"><strong>Заметка:</strong> ${esc(visit.note)}</div>` : ''}`;
}

function renderVisits() {
  const today = todayDate();
  const list = sortedVisits().filter(visit => !isPastVisit(visit, today));
  document.getElementById('visitsList').innerHTML = list.length ? list.map(visit => `
    <article class="visit-card">
      <div class="visit-info">${visitDetails(visit)}</div>
      <button type="button" class="visit-edit" data-visit-id="${esc(visit.id)}"
        aria-label="Редактировать ${esc(visit.name)}" title="Редактировать">✎</button>
    </article>`).join('') : '<div class="visit-empty">Пока нет запланированных визитов.</div>';
}

function renderVisitHistory() {
  const today = todayDate();
  const list = sortedVisits().filter(visit => isPastVisit(visit, today));
  document.getElementById('visitHistoryList').innerHTML = list.length
    ? list.map(visit => `
        <article class="visit-history-item">
          <div class="visit-info">${visitDetails(visit)}</div>
          <button type="button" class="visit-edit" data-history-visit-id="${esc(visit.id)}"
            aria-label="Редактировать ${esc(visit.name)}" title="Редактировать">✎</button>
        </article>`).join('')
    : '<div class="visit-history-empty">История пуста</div>';
}

function updateVisitsForDate() {
  if (!document.getElementById('planVisit').disabled) {
    renderVisits();
    if (visitHistoryDialog.open) renderVisitHistory();
  }
  clearTimeout(midnightTimer);
  const tomorrow = new Date();
  tomorrow.setHours(24, 0, 0, 10);
  midnightTimer = setTimeout(updateVisitsForDate, tomorrow.getTime() - Date.now());
}

function renderDoctors() {
  const list = profileData.get(state.activeId)?.doctors ?? [];
  const visible = doctorFilter.value === 'favorites' ? list.filter(doctor => doctor.favorite) : list;
  document.getElementById('doctorsList').innerHTML = visible.length ? visible.map(doctor => {
    const avatar = doctor.name.trim().split(/\s+/).slice(0, 2).map(part => part.charAt(0)).join('').toUpperCase();
    return `
      <article class="doctor-card">
        <button type="button" class="doctor-favorite" data-favorite-id="${esc(doctor.id)}" ${pendingFavorites.has(doctor.id) ? 'disabled' : ''}
          aria-label="Избранное: ${esc(doctor.name)}" aria-pressed="${doctor.favorite ? 'true' : 'false'}"
          title="${doctor.favorite ? 'Убрать из избранного' : 'Добавить в избранное'}">
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M20.8 4.9a5.5 5.5 0 0 0-7.8 0L12 6l-1-1.1a5.5 5.5 0 0 0-7.8 7.8L12 21l8.8-8.3a5.5 5.5 0 0 0 0-7.8Z"/></svg>
        </button>
        <button type="button" class="visit-edit" data-doctor-id="${esc(doctor.id)}" ${pendingFavorites.has(doctor.id) ? 'disabled' : ''}
          aria-label="Редактировать ${esc(doctor.name)}" title="Редактировать">✎</button>
        <div class="doctor-avatar" aria-hidden="true">${esc(avatar)}</div>
        <div class="doctor-name">${esc(doctor.name)}</div>
        ${doctor.specialty ? `<div class="doctor-details">Специализация: ${esc(doctor.specialty)}</div>` : ''}
        ${doctor.workplace ? `<div class="doctor-details">Место работы: ${esc(doctor.workplace)}</div>` : ''}
        ${doctor.contacts ? `<div class="doctor-details">Контакты: ${esc(doctor.contacts)}</div>` : ''}
      </article>`;
  }).join('') : `<div class="visit-empty">${doctorFilter.value === 'favorites' ? 'Пока нет понравившихся врачей.' : 'Пока нет сохранённых врачей.'}</div>`;
  const names = [...new Set(list.map(doctor => doctor.name))];
  document.getElementById('doctorSuggestions').innerHTML =
    names.map(name => `<option value="${esc(name)}"></option>`).join('');
}

function renderData() {
  const ready = profileData.has(state.activeId);
  document.getElementById('planVisit').disabled = !ready;
  document.getElementById('openVisitHistory').disabled = !ready;
  document.getElementById('addDoctor').disabled = !ready;
  doctorFilter.disabled = !ready;
  if (ready) {
    renderVisits();
    renderDoctors();
    if (visitHistoryDialog.open) renderVisitHistory();
  } else {
    document.getElementById('visitsList').replaceChildren();
    document.getElementById('doctorsList').replaceChildren();
    document.getElementById('doctorSuggestions').replaceChildren();
  }
}

async function loadProfile() {
  loading?.abort();
  const id = state.activeId;
  const cached = profileData.has(id);
  pageError.textContent = '';
  pageColumns.setAttribute('aria-busy', String(!cached));
  renderData();
  if (cached) return;

  const controller = new AbortController();
  loading = controller;
  const { signal } = controller;
  try {
    const [visits, doctors] = await Promise.all([
      api(`${pathFor(id, 'visits')}?on_date=${todayDate()}`, { signal }),
      api(pathFor(id, 'doctors'), { signal })
    ]);
    if (signal.aborted) return;
    profileData.set(id, { visits: visits.map(fromVisit), doctors: doctors.map(fromDoctor) });
    pageError.textContent = '';
    renderData();
  } catch {
    if (!signal.aborted) pageError.textContent = 'Не удалось загрузить врачей и визиты. Выберите профиль ещё раз или обновите страницу.';
  } finally {
    if (!signal.aborted) pageColumns.setAttribute('aria-busy', 'false');
  }
}

function selectProfile(id) {
  if (!state?.profiles.some(profile => profile.id === id)) return;
  if (id === state.activeId && profileData.has(id)) return;
  state.activeId = id;
  renderProfiles();
  loadProfile();
}

document.querySelector('.profile-panel').addEventListener('click', event => {
  const id = event.target.closest('[data-profile-id]')?.dataset.profileId;
  if (!id) return;
  try { localStorage.setItem(profileKey, JSON.stringify({ ...profilePreferences(), activeId: id })); }
  catch {}
  selectProfile(id);
});

async function saveRecord(profileId, collection, id, payload, record) {
  const path = pathFor(profileId, collection, id);
  const result = await api(path, payload === null ? { method: 'DELETE' } : {
    method: id === null ? 'POST' : 'PUT',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload)
  });
  const data = profileData.get(profileId);
  if (id === null) data[collection] = [{ ...record, id: String(result.id) }, ...data[collection]];
  else if (payload === null) data[collection] = data[collection].filter(item => item.id !== id);
  else data[collection] = data[collection].map(item => item.id === id ? { ...record, id } : item);
  if (collection === 'visits') visitUpdates?.postMessage({ account: profileKey, profileId });
}

function bindFormDialog(modal, editor, cancelButton) {
  const cancel = () => { if (!editor.dataset.saving) modal.close(); };
  document.getElementById(cancelButton).addEventListener('click', cancel);
  modal.addEventListener('click', event => { if (event.target === modal) cancel(); });
  modal.addEventListener('cancel', event => { if (editor.dataset.saving) event.preventDefault(); });
}

async function saveForm(modal, editor, error, action, failure) {
  if (editor.dataset.saving) return;
  editor.dataset.saving = 'true';
  const controls = editor.querySelectorAll('button, input, textarea');
  controls.forEach(control => { control.disabled = true; });
  error.textContent = '';
  try {
    await action();
    pageError.textContent = '';
    renderData();
    modal.close();
  } catch {
    error.textContent = failure;
  } finally {
    delete editor.dataset.saving;
    controls.forEach(control => { control.disabled = false; });
  }
}

function openVisit(id = null) {
  const list = profileData.get(state.activeId)?.visits ?? [];
  const visit = id === null ? null : list.find(item => item.id === id);
  if (id !== null && !visit) {
    pageError.textContent = 'Визит не найден. Обновите страницу.';
    return;
  }
  editingId = id;
  editingProfileId = state.activeId;
  document.getElementById('visitDialogTitle').textContent = visit ? 'Редактировать визит' : 'Запланировать визит';
  document.getElementById('visitName').value = visit ? visit.name : '';
  document.getElementById('visitDoctor').value = visit ? visit.doctor || '' : '';
  document.getElementById('visitDate').value = visit ? visit.date || '' : '';
  document.getElementById('visitNote').value = visit ? visit.note || '' : '';
  document.getElementById('visitDelete').hidden = !visit;
  visitError.textContent = '';
  dialog.showModal();
  document.getElementById('visitName').focus();
}

document.getElementById('planVisit').addEventListener('click', () => openVisit());
document.getElementById('openVisitHistory').addEventListener('click', () => {
  renderVisitHistory();
  visitHistoryDialog.showModal();
});
document.getElementById('closeVisitHistory').addEventListener('click', () => visitHistoryDialog.close());
visitHistoryDialog.addEventListener('click', event => {
  if (event.target === visitHistoryDialog) visitHistoryDialog.close();
});
document.getElementById('visitHistoryList').addEventListener('click', event => {
  const button = event.target.closest('[data-history-visit-id]');
  if (!button) return;
  visitHistoryDialog.close();
  returnToHistory = true;
  openVisit(button.dataset.historyVisitId);
});
document.getElementById('visitsList').addEventListener('click', event => {
  const button = event.target.closest('[data-visit-id]');
  if (button) openVisit(button.dataset.visitId);
});
bindFormDialog(dialog, form, 'visitCancel');
dialog.addEventListener('close', () => {
  if (returnToHistory) {
    returnToHistory = false;
    renderVisitHistory();
    visitHistoryDialog.showModal();
  }
});

form.addEventListener('submit', event => {
  event.preventDefault();
  const name = document.getElementById('visitName').value.trim();
  const doctor = document.getElementById('visitDoctor').value.trim();
  const date = document.getElementById('visitDate').value || null;
  const note = document.getElementById('visitNote').value.trim();
  if (!name) {
    visitError.textContent = 'Введите название визита.';
    document.getElementById('visitName').focus();
    return;
  }
  saveForm(dialog, form, visitError, () => saveRecord(editingProfileId, 'visits', editingId,
    { title: name, doctor_name: doctor, date, note }, { name, doctor, date, note }),
    'Не удалось сохранить визит. Попробуйте ещё раз.');
});

document.getElementById('visitDelete').addEventListener('click', () => {
  if (editingId === null || !confirm('Удалить этот визит?')) return;
  saveForm(dialog, form, visitError, () => saveRecord(editingProfileId, 'visits', editingId, null),
    'Не удалось удалить визит. Попробуйте ещё раз.');
});

function openDoctor(id = null) {
  const list = profileData.get(state.activeId)?.doctors ?? [];
  const doctor = id === null ? null : list.find(item => item.id === id);
  if (id !== null && !doctor) {
    pageError.textContent = 'Врач не найден. Обновите страницу.';
    return;
  }
  editingDoctorId = id;
  editingDoctorProfileId = state.activeId;
  document.getElementById('doctorDialogTitle').textContent = doctor ? 'Редактировать врача' : 'Добавить врача';
  document.getElementById('doctorName').value = doctor ? doctor.name : '';
  document.getElementById('doctorSpecialty').value = doctor ? doctor.specialty || '' : '';
  document.getElementById('doctorWorkplace').value = doctor ? doctor.workplace || '' : '';
  document.getElementById('doctorContacts').value = doctor ? doctor.contacts || '' : '';
  document.getElementById('doctorDelete').hidden = !doctor;
  doctorError.textContent = '';
  doctorDialog.showModal();
  document.getElementById('doctorName').focus();
}

document.getElementById('addDoctor').addEventListener('click', () => openDoctor());
doctorFilter.addEventListener('change', renderDoctors);
document.getElementById('doctorsList').addEventListener('click', async event => {
  const favoriteButton = event.target.closest('[data-favorite-id]');
  if (favoriteButton) {
    const profileId = state.activeId;
    const id = favoriteButton.dataset.favoriteId;
    const doctor = profileData.get(profileId).doctors.find(item => item.id === id);
    if (!doctor || pendingFavorites.has(id)) return;
    pendingFavorites.add(id);
    favoriteButton.disabled = true;
    favoriteButton.closest('.doctor-card').querySelector('.visit-edit').disabled = true;
    try {
      const updated = { ...doctor, favorite: !doctor.favorite };
      await saveRecord(profileId, 'doctors', id, toDoctor(updated), updated);
      if (state.activeId === profileId) pageError.textContent = '';
    } catch {
      if (state.activeId === profileId) pageError.textContent = 'Не удалось изменить избранное. Попробуйте ещё раз.';
    } finally {
      pendingFavorites.delete(id);
      if (state.activeId === profileId) {
        const restoreFocus = document.activeElement === document.body;
        renderDoctors();
        if (restoreFocus) {
          const updatedButton = document.querySelector(`[data-favorite-id="${id}"]`);
          (updatedButton || doctorFilter).focus();
        }
      }
    }
    return;
  }
  const button = event.target.closest('[data-doctor-id]');
  if (button) openDoctor(button.dataset.doctorId);
});
bindFormDialog(doctorDialog, doctorForm, 'doctorCancel');

doctorForm.addEventListener('submit', event => {
  event.preventDefault();
  const name = document.getElementById('doctorName').value.trim();
  const specialty = document.getElementById('doctorSpecialty').value.trim();
  const workplace = document.getElementById('doctorWorkplace').value.trim();
  const contacts = document.getElementById('doctorContacts').value.trim();
  if (!name) {
    doctorError.textContent = 'Введите ФИО врача.';
    document.getElementById('doctorName').focus();
    return;
  }
  const previous = profileData.get(editingDoctorProfileId).doctors.find(item => item.id === editingDoctorId);
  const record = { name, specialty, workplace, contacts, favorite: previous?.favorite ?? false };
  saveForm(doctorDialog, doctorForm, doctorError,
    () => saveRecord(editingDoctorProfileId, 'doctors', editingDoctorId, toDoctor(record), record),
    'Не удалось сохранить врача. Попробуйте ещё раз.');
});

document.getElementById('doctorDelete').addEventListener('click', () => {
  if (editingDoctorId === null || !confirm('Удалить этого врача? Существующие визиты не изменятся.')) return;
  saveForm(doctorDialog, doctorForm, doctorError,
    () => saveRecord(editingDoctorProfileId, 'doctors', editingDoctorId, null),
    'Не удалось удалить врача. Попробуйте ещё раз.');
});

window.addEventListener('storage', event => {
  if (event.key === profileKey && !dialog.open && !doctorDialog.open && !visitHistoryDialog.open) {
    selectProfile(profilePreferences().activeId);
  }
});
window.addEventListener('pageshow', event => {
  if (event.persisted) location.reload();
});
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') updateVisitsForDate();
});

function start() {
  try {
    const session = JSON.parse(document.getElementById('browserSession').textContent);
    if (!session.patients.length) {
      pageError.textContent = 'У аккаунта пока нет профиля пациента.';
      return;
    }
    profileKey = `medspace-data-v2:${session.user_id}`;
    const profiles = session.patients.map(profileFromPatient);
    const selected = profilePreferences().activeId;
    const profile = profiles.find(item => item.id === selected)
      ?? profiles.find(item => item.isSelf) ?? profiles[0];
    state = { profiles, activeId: null };
    selectProfile(profile.id);
    updateVisitsForDate();
  } catch {
    pageError.textContent = 'Не удалось загрузить профили. Обновите страницу.';
  }
}

start();

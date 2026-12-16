const PROFILE_STORE_KEY = 'medspace-data-v1';
const VISITS_STORE_KEY = 'medspace-visits-v1';
const DOCTORS_STORE_KEY = 'medspace-doctors-v1';

const DEFAULT_STATE = {
  activeId: 'p1',
  profiles: [
    { id: 'p1', last: 'Егорченкова', first: 'Анастасия', middle: 'Дмитриевна', age: 43, height: 168, weight: 61 },
    { id: 'p2', last: 'Егорченков', first: 'Сергей', middle: '', age: null, height: null, weight: null },
    { id: 'p3', last: 'Егорченкова', first: 'Кира', middle: '', age: null, height: null, weight: null },
    { id: 'p4', last: 'Егорченков', first: 'Мирослав', middle: '', age: null, height: null, weight: null }
  ],
  entries: {},
  monthFilter: null
};

const dialog = document.getElementById('visitDialog');
const form = document.getElementById('visitForm');
const visitHistoryDialog = document.getElementById('visitHistoryDialog');
const doctorDialog = document.getElementById('doctorDialog');
const doctorFilter = document.getElementById('doctorFilter');
const pageError = document.getElementById('pageError');
const visitError = document.getElementById('visitError');
const doctorError = document.getElementById('doctorError');
let state;
let visits;
let doctors;
let editingId = null;
let editingProfileId = null;
let editingDoctorId = null;
let editingDoctorProfileId = null;
let returnToHistory = false;
let midnightTimer;

function readProfileState() {
  const raw = localStorage.getItem(PROFILE_STORE_KEY);
  if (raw === null) return JSON.parse(JSON.stringify(DEFAULT_STATE));
  const saved = JSON.parse(raw);
  if (!saved || !Array.isArray(saved.profiles) || !saved.profiles.length) {
    throw new Error('Неверный формат профилей');
  }
  if (!saved.profiles.some(profile => profile.id === saved.activeId)) {
    saved.activeId = saved.profiles[0].id;
  }
  return saved;
}

function readProfileLists(key, label) {
  const raw = localStorage.getItem(key);
  if (raw === null) return {};
  const saved = JSON.parse(raw);
  if (!saved || typeof saved !== 'object' || Array.isArray(saved) ||
      Object.values(saved).some(list => !Array.isArray(list))) {
    throw new Error(`Неверный формат: ${label}`);
  }
  return saved;
}

function readVisits() {
  return readProfileLists(VISITS_STORE_KEY, 'визиты');
}

function readDoctors() {
  return readProfileLists(DOCTORS_STORE_KEY, 'врачи');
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
  const active = state.profiles.find(profile => profile.id === state.activeId);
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
  return (visits[state.activeId] || []).slice()
    .sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0));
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
  const list = (doctors[state.activeId] || []).slice()
    .sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0));
  const visible = doctorFilter.value === 'favorites' ? list.filter(doctor => doctor.favorite) : list;
  document.getElementById('doctorsList').innerHTML = visible.length ? visible.map(doctor => {
    const avatar = doctor.name.trim().split(/\s+/).slice(0, 2).map(part => part.charAt(0)).join('').toUpperCase();
    return `
      <article class="doctor-card">
        <button type="button" class="doctor-favorite" data-favorite-id="${esc(doctor.id)}"
          aria-label="Избранное: ${esc(doctor.name)}" aria-pressed="${doctor.favorite ? 'true' : 'false'}"
          title="${doctor.favorite ? 'Убрать из избранного' : 'Добавить в избранное'}">
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M20.8 4.9a5.5 5.5 0 0 0-7.8 0L12 6l-1-1.1a5.5 5.5 0 0 0-7.8 7.8L12 21l8.8-8.3a5.5 5.5 0 0 0 0-7.8Z"/></svg>
        </button>
        <button type="button" class="visit-edit" data-doctor-id="${esc(doctor.id)}"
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

function refresh() {
  try {
    state = readProfileState();
    visits = readVisits();
    doctors = readDoctors();
    pageError.textContent = '';
    document.getElementById('planVisit').disabled = false;
    document.getElementById('openVisitHistory').disabled = false;
    document.getElementById('addDoctor').disabled = false;
    doctorFilter.disabled = false;
    renderProfiles();
    renderVisits();
    if (visitHistoryDialog.open) renderVisitHistory();
    renderDoctors();
  } catch (error) {
    console.error('Не удалось загрузить визиты, врачей или профили', error);
    pageError.textContent = 'Не удалось загрузить данные. Проверьте доступность хранилища браузера.';
    document.getElementById('planVisit').disabled = true;
    document.getElementById('openVisitHistory').disabled = true;
    document.getElementById('addDoctor').disabled = true;
    doctorFilter.disabled = true;
    document.getElementById('visitsList').textContent = '';
    document.getElementById('doctorsList').textContent = '';
    if (visitHistoryDialog.open) {
      document.getElementById('visitHistoryList').textContent = 'Не удалось загрузить историю визитов. Проверьте доступность хранилища браузера.';
    }
  }
}

document.querySelector('.profile-panel').addEventListener('click', event => {
  const button = event.target.closest('[data-profile-id]');
  if (!button) return;
  try {
    const latest = readProfileState();
    const latestVisits = readVisits();
    const latestDoctors = readDoctors();
    if (!latest.profiles.some(profile => profile.id === button.dataset.profileId)) {
      throw new Error('Профиль не найден');
    }
    latest.activeId = button.dataset.profileId;
    localStorage.setItem(PROFILE_STORE_KEY, JSON.stringify(latest));
    state = latest;
    visits = latestVisits;
    doctors = latestDoctors;
    pageError.textContent = '';
    renderProfiles();
    renderVisits();
    renderDoctors();
  } catch (error) {
    console.error('Не удалось выбрать профиль', error);
    pageError.textContent = 'Не удалось выбрать профиль. Проверьте доступность хранилища браузера.';
  }
});

function openVisit(id = null) {
  const list = visits[state.activeId] || [];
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
document.getElementById('visitCancel').addEventListener('click', () => dialog.close());
dialog.addEventListener('click', event => {
  if (event.target === dialog) dialog.close();
});
dialog.addEventListener('close', () => {
  refresh();
  if (returnToHistory) {
    returnToHistory = false;
    if (!document.getElementById('openVisitHistory').disabled) {
      renderVisitHistory();
      visitHistoryDialog.showModal();
    }
  }
});

form.addEventListener('submit', event => {
  event.preventDefault();
  const name = document.getElementById('visitName').value.trim();
  const doctor = document.getElementById('visitDoctor').value.trim();
  const date = document.getElementById('visitDate').value;
  const note = document.getElementById('visitNote').value.trim();
  if (!name) {
    visitError.textContent = 'Введите название визита.';
    document.getElementById('visitName').focus();
    return;
  }
  try {
    const latestState = readProfileState();
    const latestVisits = readVisits();
    if (!latestState.profiles.some(profile => profile.id === editingProfileId)) {
      throw new Error('Профиль был удалён');
    }
    const list = latestVisits[editingProfileId] || (latestVisits[editingProfileId] = []);
    if (editingId !== null) {
      const index = list.findIndex(visit => visit.id === editingId);
      if (index < 0) throw new Error('Визит был удалён');
      list[index] = { ...list[index], name, doctor, date, note };
    } else {
      list.push({ id: `${Date.now()}-${Math.random().toString(36).slice(2)}`, name, doctor, date, note, createdAt: Date.now() });
    }
    localStorage.setItem(VISITS_STORE_KEY, JSON.stringify(latestVisits));
    dialog.close();
  } catch (error) {
    console.error('Не удалось сохранить визит', error);
    visitError.textContent = 'Не удалось сохранить визит. Проверьте профиль и доступность хранилища браузера.';
  }
});

document.getElementById('visitDelete').addEventListener('click', () => {
  if (editingId === null || !confirm('Удалить этот визит?')) return;
  try {
    const latestVisits = readVisits();
    const list = latestVisits[editingProfileId] || [];
    if (!list.some(visit => visit.id === editingId)) throw new Error('Визит был удалён');
    latestVisits[editingProfileId] = list.filter(visit => visit.id !== editingId);
    localStorage.setItem(VISITS_STORE_KEY, JSON.stringify(latestVisits));
    dialog.close();
  } catch (error) {
    console.error('Не удалось удалить визит', error);
    visitError.textContent = 'Не удалось удалить визит. Проверьте доступность хранилища браузера.';
  }
});

function openDoctor(id = null) {
  const list = doctors[state.activeId] || [];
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
document.getElementById('doctorsList').addEventListener('click', event => {
  const favoriteButton = event.target.closest('[data-favorite-id]');
  if (favoriteButton) {
    try {
      const latestState = readProfileState();
      const latestDoctors = readDoctors();
      if (!latestState.profiles.some(profile => profile.id === state.activeId)) {
        throw new Error('Профиль был удалён');
      }
      const doctor = (latestDoctors[state.activeId] || []).find(item => item.id === favoriteButton.dataset.favoriteId);
      if (!doctor) throw new Error('Врач был удалён');
      doctor.favorite = !doctor.favorite;
      localStorage.setItem(DOCTORS_STORE_KEY, JSON.stringify(latestDoctors));
      doctors = latestDoctors;
      pageError.textContent = '';
      renderDoctors();
      const updatedButton = [...document.querySelectorAll('[data-favorite-id]')]
        .find(item => item.dataset.favoriteId === favoriteButton.dataset.favoriteId);
      (updatedButton || doctorFilter).focus();
    } catch (error) {
      console.error('Не удалось изменить избранное', error);
      pageError.textContent = 'Не удалось изменить избранное. Проверьте профиль и доступность хранилища браузера.';
    }
    return;
  }
  const button = event.target.closest('[data-doctor-id]');
  if (button) openDoctor(button.dataset.doctorId);
});
document.getElementById('doctorCancel').addEventListener('click', () => doctorDialog.close());
doctorDialog.addEventListener('click', event => {
  if (event.target === doctorDialog) doctorDialog.close();
});
doctorDialog.addEventListener('close', refresh);

document.getElementById('doctorForm').addEventListener('submit', event => {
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
  try {
    const latestState = readProfileState();
    const latestDoctors = readDoctors();
    if (!latestState.profiles.some(profile => profile.id === editingDoctorProfileId)) {
      throw new Error('Профиль был удалён');
    }
    const list = latestDoctors[editingDoctorProfileId] || (latestDoctors[editingDoctorProfileId] = []);
    if (editingDoctorId !== null) {
      const index = list.findIndex(doctor => doctor.id === editingDoctorId);
      if (index < 0) throw new Error('Врач был удалён');
      list[index] = { ...list[index], name, specialty, workplace, contacts };
    } else {
      list.push({ id: `${Date.now()}-${Math.random().toString(36).slice(2)}`, name, specialty, workplace, contacts, createdAt: Date.now() });
    }
    localStorage.setItem(DOCTORS_STORE_KEY, JSON.stringify(latestDoctors));
    doctorDialog.close();
  } catch (error) {
    console.error('Не удалось сохранить врача', error);
    doctorError.textContent = 'Не удалось сохранить врача. Проверьте профиль и доступность хранилища браузера.';
  }
});

document.getElementById('doctorDelete').addEventListener('click', () => {
  if (editingDoctorId === null || !confirm('Удалить этого врача? Существующие визиты не изменятся.')) return;
  try {
    const latestDoctors = readDoctors();
    const list = latestDoctors[editingDoctorProfileId] || [];
    if (!list.some(doctor => doctor.id === editingDoctorId)) throw new Error('Врач был удалён');
    latestDoctors[editingDoctorProfileId] = list.filter(doctor => doctor.id !== editingDoctorId);
    localStorage.setItem(DOCTORS_STORE_KEY, JSON.stringify(latestDoctors));
    doctorDialog.close();
  } catch (error) {
    console.error('Не удалось удалить врача', error);
    doctorError.textContent = 'Не удалось удалить врача. Проверьте доступность хранилища браузера.';
  }
});

window.addEventListener('storage', event => {
  if (!dialog.open && !doctorDialog.open &&
      (event.key === PROFILE_STORE_KEY || event.key === VISITS_STORE_KEY || event.key === DOCTORS_STORE_KEY || event.key === null)) {
    refresh();
  }
});
window.addEventListener('pageshow', () => {
  if (!dialog.open && !doctorDialog.open) refresh();
  updateVisitsForDate();
});
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible') updateVisitsForDate();
});

refresh();
updateVisitsForDate();

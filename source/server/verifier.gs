/**
 * frieNDS verifier - confirms e-mail addresses with a 6-digit code and decides which frieNDS
 * account owns which RetroAchievements account.
 * Runs on Google Apps Script (free). Devices can never do either themselves: the Firestore
 * rules accept confirmations and links only from the "verifier" user, whose password exists only in this project.
 *
 * Script Properties to fill in (Project Settings > Script Properties):
 *   FIREBASE_KEY  Web API key of the Firebase project
 *   PROJECT_ID    Firebase project ID
 *   RA_KEY        a RetroAchievements Web API key (yours)
 * Then run setup() once and publish the rules it prints.
 */
var CODE_MINUTES = 15, STARTS_PER_HOUR = 10, CHECKS_PER_HOUR = 60;
var MAILS_PER_HOUR = 5, MAIL_CHECKS_PER_HOUR = 20, MAIL_TRIES = 5;   // wrong attempts before a mailed code dies

function prop(k) { return PropertiesService.getScriptProperties().getProperty(k) || ''; }
function base(k, d) { return prop(k) || d; }   // only the tests set these
function authUrl() { return base('AUTH_URL', 'https://identitytoolkit.googleapis.com/v1'); }
function storeUrl() { return base('STORE_URL', 'https://firestore.googleapis.com/v1'); }
function raUrl() { return base('RA_URL', 'https://retroachievements.org/API/'); }

function Refused(key) { this.key = key; }

function http(url, body, token, method) {
  var o = { muteHttpExceptions: true, method: method || (body ? 'post' : 'get'), headers: {} };
  if (body) { o.contentType = 'application/json'; o.payload = JSON.stringify(body); }
  if (token) o.headers.Authorization = 'Bearer ' + token;
  var r = UrlFetchApp.fetch(url, o), j = null;
  try { j = JSON.parse(r.getContentText()); } catch (e) { }
  return { code: r.getResponseCode(), json: j };
}

// ---- who is asking? Firebase checks the signature and expiry of the token.
function caller(token) {
  if (typeof token !== 'string' || !token) throw new Refused('err_session');
  var r = http(authUrl() + '/accounts:lookup?key=' + prop('FIREBASE_KEY'), { idToken: token });
  if (r.code >= 500) throw new Refused('err_server');
  var u = r.code === 200 && r.json && r.json.users && r.json.users[0];
  if (!u || u.disabled) throw new Refused('err_session');
  return u;
}

function limit(kind, uid, max) {
  var c = CacheService.getScriptCache(), k = kind + ':' + uid + ':' + Math.floor(Date.now() / 3600000), n = Number(c.get(k) || 0) + 1;
  if (n > max) throw new Refused('err_many');
  c.put(k, String(n), 3600);
}

// ---- RetroAchievements. The ULID never changes, the user name can.
function raProfile(user) {
  var r = http(raUrl() + 'API_GetUserProfile.php?y=' + encodeURIComponent(prop('RA_KEY')) + '&u=' + encodeURIComponent(user));
  if (r.code === 404) throw new Refused('err_user');
  if (r.code !== 200) throw new Refused('err_server');
  if (!r.json || !r.json.User || !/^[0-9A-Z]{26}$/.test(String(r.json.ULID))) throw new Refused('err_user');
  return { id: String(r.json.ULID), user: String(r.json.User), motto: String(r.json.Motto || '') };
}

// ---- Firestore, always as the verifier user
function verifierToken(fresh) {
  var c = CacheService.getScriptCache(), t = fresh ? null : c.get('verifier');
  if (t) return t;
  var r = http(authUrl() + '/accounts:signInWithPassword?key=' + prop('FIREBASE_KEY'), { email: prop('VERIFIER_MAIL'), password: prop('VERIFIER_PASS'), returnSecureToken: true });
  if (r.code !== 200 || !r.json.idToken) throw new Refused('err_server');
  c.put('verifier', r.json.idToken, 3000);
  return r.json.idToken;
}
function docName(path) { return 'projects/' + prop('PROJECT_ID') + '/databases/(default)/documents/' + path; }
function readDoc(path) {
  var r = http(storeUrl() + '/' + docName(path), null, verifierToken());
  if (r.code === 404) return null;
  if (r.code !== 200) throw new Refused('err_server');
  var o = {}, f = r.json.fields || {};
  for (var k in f) o[k] = f[k].stringValue;
  return o;
}
function setDoc(path, o) {
  var f = {};
  for (var k in o) f[k] = { stringValue: String(o[k]) };
  return { update: { name: docName(path), fields: f } };
}
function dropDoc(path) { return { 'delete': docName(path) }; }
function commit(writes) {   // all or nothing
  var r = http(storeUrl() + '/projects/' + prop('PROJECT_ID') + '/databases/(default)/documents:commit', { writes: writes }, verifierToken());
  if (r.code !== 200) throw new Refused('err_server');
}

// ---- e-mail address
var MAIL = {   // subject, text; CODE is replaced
  tr: ['frieNDS doğrulama kodun: CODE', 'frieNDS hesabını açmak için kodun: CODE\n\nKod 15 dakika geçerlidir. Kimseyle paylaşma. Bunu sen istemediysen bu e-postayı yok say.'],
  en: ['Your frieNDS code: CODE', 'Your code to create a frieNDS account: CODE\n\nIt is valid for 15 minutes. Do not share it. If you did not ask for this, ignore this e-mail.'],
  de: ['Dein frieNDS-Code: CODE', 'Dein Code für das frieNDS-Konto: CODE\n\nEr gilt 15 Minuten. Gib ihn nicht weiter. Falls du das nicht warst, ignoriere diese E-Mail.'],
  fr: ['Votre code frieNDS : CODE', 'Votre code pour créer un compte frieNDS : CODE\n\nIl est valable 15 minutes. Ne le partagez pas. Si vous n\'avez rien demandé, ignorez cet e-mail.'],
  es: ['Tu código de frieNDS: CODE', 'Tu código para crear una cuenta frieNDS: CODE\n\nVale 15 minutos. No lo compartas. Si no lo pediste, ignora este correo.'],
  it: ['Il tuo codice frieNDS: CODE', 'Il tuo codice per creare un account frieNDS: CODE\n\nVale 15 minuti. Non condividerlo. Se non lo hai chiesto, ignora questa e-mail.'],
  pt: ['Seu código frieNDS: CODE', 'Seu código para criar uma conta frieNDS: CODE\n\nVale por 15 minutos. Não compartilhe. Se não foi você, ignore este e-mail.'],
  ru: ['Ваш код frieNDS: CODE', 'Код для создания аккаунта frieNDS: CODE\n\nДействует 15 минут. Никому его не сообщайте. Если вы его не запрашивали, проигнорируйте письмо.'],
  pl: ['Twój kod frieNDS: CODE', 'Twój kod do utworzenia konta frieNDS: CODE\n\nJest ważny 15 minut. Nie udostępniaj go. Jeśli to nie Ty, zignoruj tę wiadomość.'],
  nl: ['Je frieNDS-code: CODE', 'Je code om een frieNDS-account te maken: CODE\n\nGeldig voor 15 minuten. Deel hem niet. Niet aangevraagd? Negeer deze e-mail.']
};
function confirmed(uid) { return readDoc('verified/' + uid) !== null; }
function confirm(uid) { commit([setDoc('verified/' + uid, { at: new Date().toISOString() })]); return { done: true }; }
function randomBytes() { return Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, Utilities.getUuid() + Utilities.getUuid()).map(function (b) { return b & 255; }); }

function mailSend(uid, q, u) {
  if (confirmed(uid)) return { done: true };
  if (u.emailVerified) return confirm(uid);
  var to = String(u.email || '');
  if (!/^[^\s,;<>"]+@[^\s,;<>"]+$/.test(to)) throw new Refused('err_mail');
  limit('mail', uid, MAILS_PER_HOUR);
  limit('mailto', to, MAILS_PER_HOUR);   // nobody can flood a stranger's inbox through us
  if (MailApp.getRemainingDailyQuota() < 1) throw new Refused('err_mailquota');
  var h = randomBytes(), code = String(1000000 + (h[0] * 16777216 + h[1] * 65536 + h[2] * 256 + h[3]) % 1000000).slice(1);
  var t = MAIL.hasOwnProperty(q.lang) ? MAIL[q.lang] : MAIL.en;
  try { MailApp.sendEmail({ to: to, name: 'frieNDS', subject: t[0].replace('CODE', code), body: t[1].replace('CODE', code) }); }
  catch (x) { console.error(x); throw new Refused('err_mailquota'); }
  CacheService.getScriptCache().put('mail:' + uid, JSON.stringify({ code: code, left: MAIL_TRIES, until: Date.now() + CODE_MINUTES * 60000 }), CODE_MINUTES * 60);
  return {};
}

function mailCheck(uid, q, u) {
  if (confirmed(uid)) return { done: true };
  if (u.emailVerified) return confirm(uid);   // opened the link that Firebase sends when the daily mail quota is used up
  var lock = LockService.getScriptLock();     // one at a time, so parallel guesses cannot outrun the counter
  if (!lock.tryLock(20000)) throw new Refused('err_server');
  try {
    limit('mailcheck', uid, MAIL_CHECKS_PER_HOUR);
    var c = CacheService.getScriptCache(), k = 'mail:' + uid, p = JSON.parse(c.get(k) || 'null'), left = p ? Math.floor((p.until - Date.now()) / 1000) : 0;
    if (left < 1) throw new Refused('err_mailexpired');
    if (String(q.code) !== p.code) {
      if (--p.left < 1) { c.remove(k); throw new Refused('err_mailexpired'); }
      c.put(k, JSON.stringify(p), left);
      throw new Refused('err_mailcode');
    }
    c.remove(k);
  } finally { lock.releaseLock(); }
  return confirm(uid);
}

// ---- RetroAchievements link
function newCode() {   // 40 random bits, no look-alike characters
  var h = randomBytes(), a = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789', s = '';
  for (var i = 0; i < 8; i++) s += a.charAt(h[i] % 32);
  return 'FND-' + s.slice(0, 4) + '-' + s.slice(4);
}

function start(uid, q) {
  if (!/^[A-Za-z0-9_]{2,26}$/.test(String(q.user))) throw new Refused('err_user');
  if (!confirmed(uid)) throw new Refused('err_unverified');
  limit('start', uid, STARTS_PER_HOUR);
  var ra = raProfile(q.user), own = readDoc('owners/' + uid);
  if (own && own.ra !== ra.id) throw new Refused('err_haslink');
  var code = newCode();
  CacheService.getScriptCache().put('code:' + uid, JSON.stringify({ id: ra.id, code: code }), CODE_MINUTES * 60);
  return { code: code, user: ra.user, seconds: CODE_MINUTES * 60 };
}

function check(uid) {
  limit('check', uid, CHECKS_PER_HOUR);
  var c = CacheService.getScriptCache(), p = JSON.parse(c.get('code:' + uid) || 'null');
  if (!p) throw new Refused('err_expired');
  var ra = raProfile(p.id);
  if (ra.id !== p.id) throw new Refused('err_user');
  if (ra.motto.toUpperCase().indexOf(p.code) < 0) throw new Refused('err_code');
  var lock = LockService.getScriptLock();
  if (!lock.tryLock(20000)) throw new Refused('err_server');
  try {
    var own = readDoc('owners/' + uid), link = readDoc('links/' + ra.id), now = new Date().toISOString();
    if (own && own.ra !== ra.id) throw new Refused('err_haslink');
    var w = [setDoc('links/' + ra.id, { uid: uid, user: ra.user, at: now }), setDoc('owners/' + uid, { ra: ra.id, user: ra.user, at: now })];
    if (link && link.uid !== uid) w.push(dropDoc('owners/' + link.uid));   // the proven owner takes it over, the old account loses it
    commit(w);
  } finally { lock.releaseLock(); }
  c.remove('code:' + uid);
  return { user: ra.user };
}

function forget(uid) { unlink(uid); commit([dropDoc('verified/' + uid)]); return {}; }   // the account is being deleted

function unlink(uid) {
  var lock = LockService.getScriptLock();
  if (!lock.tryLock(20000)) throw new Refused('err_server');
  try {
    var own = readDoc('owners/' + uid);
    if (!own) return {};
    var link = readDoc('links/' + own.ra), w = [dropDoc('owners/' + uid)];
    if (link && link.uid === uid) w.push(dropDoc('links/' + own.ra));
    commit(w);
  } finally { lock.releaseLock(); }
  return {};
}

var ACTIONS = { 'mail-send': mailSend, 'mail-check': mailCheck, start: start, check: check, unlink: unlink, forget: forget };
function doPost(e) {
  var out;
  try {
    var q = JSON.parse(e.postData.contents), f = ACTIONS.hasOwnProperty(q.action) && ACTIONS[q.action];
    if (!f) throw new Refused('err_server');
    var u = caller(q.token);
    out = f(u.localId, q, u);
    out.ok = true;
  } catch (x) {
    if (!(x instanceof Refused)) console.error(x && x.stack || x);
    out = { ok: false, error: x instanceof Refused ? x.key : 'err_server' };
  }
  return ContentService.createTextOutput(JSON.stringify(out)).setMimeType(ContentService.MimeType.JSON);
}
function doGet() { return ContentService.createTextOutput('frieNDS verifier is running.'); }

// ---- run once from the editor
function setup() {
  ['FIREBASE_KEY', 'PROJECT_ID', 'RA_KEY'].forEach(function (k) { if (!prop(k)) throw new Error('Script property is missing: ' + k); });
  var s = PropertiesService.getScriptProperties();
  if (!prop('VERIFIER_UID')) {
    var mail = 'verifier-' + Utilities.getUuid().slice(0, 8) + '@friends.invalid', pass = Utilities.getUuid() + Utilities.getUuid();
    var r = http(authUrl() + '/accounts:signUp?key=' + prop('FIREBASE_KEY'), { email: mail, password: pass, returnSecureToken: true });
    if (r.code !== 200) throw new Error('Firebase refused: ' + JSON.stringify(r.json) + '. Is Email/Password sign-in enabled?');
    s.setProperties({ VERIFIER_MAIL: mail, VERIFIER_PASS: pass, VERIFIER_UID: r.json.localId });
  }
  console.log('E-mails left today: ' + MailApp.getRemainingDailyQuota());   // also makes Google ask for the permission to send
  raProfile('Scott');   // throws if RetroAchievements cannot be reached or the key is wrong
  console.log('Copy everything below into Firestore Database > Rules and press Publish:\n\n' + rulesText(prop('VERIFIER_UID')));
}

function rulesText(uid) {
  return [
    "rules_version = '2';",
    "service cloud.firestore {",
    "  match /databases/{db}/documents {",
    "    function signedIn() { return request.auth != null; }",
    "    function me(uid) { return signedIn() && request.auth.uid == uid; }",
    "    function confirmed() { return exists(/databases/$(db)/documents/verified/$(request.auth.uid)); }",
    "    function verifier() { return signedIn() && request.auth.uid == '" + uid + "'; }",
    "    // name and avatar: everyone with an account can open one, only the owner can change it",
    "    match /profiles/{uid} {",
    "      allow get: if signedIn();",
    "      allow create, update: if me(uid) && confirmed() && request.resource.data.keys().hasOnly(['name', 'avatar'])",
    "        && request.resource.data.name is string && request.resource.data.name.size() >= 1 && request.resource.data.name.size() <= 24",
    "        && request.resource.data.avatar is string && request.resource.data.avatar.matches('AVT-[A-Z2-9]{5}-[A-Z2-9]{5}');",
    "      allow delete: if me(uid);",
    "    }",
    "    // friend list: private",
    "    match /users/{uid} {",
    "      allow get, delete: if me(uid);",
    "      allow create, update: if me(uid) && confirmed() && request.resource.data.keys().hasOnly(['friends'])",
    "        && request.resource.data.friends is list && request.resource.data.friends.size() <= 200;",
    "    }",
    "    // confirmed e-mail addresses and RetroAchievements links: written by the verifier only",
    "    match /verified/{uid} { allow get: if me(uid) || verifier(); allow write: if verifier(); }",
    "    match /links/{ra} { allow get: if signedIn(); allow write: if verifier(); }",
    "    match /owners/{uid} { allow get: if me(uid) || verifier(); allow write: if verifier(); }",
    "  }",
    "}"].join('\n');
}

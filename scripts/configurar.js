#!/usr/bin/env node
// Configura una copia recién clonada del repo (macOS y Windows). Lo llaman setup-mac.sh y setup-windows.ps1.
//
//   node scripts/configurar.js              crea lo que falte; no toca lo que ya existe
//   node scripts/configurar.js --regenerar  genera contraseñas nuevas y reescribe todo
//
// Crea (todo está en .gitignore):
//   credenciales.txt            contraseñas de nodo1, panel y admin
//   broker/passwordfile         usuarios de Mosquitto
//   firmware/secrets.h          contraseña de nodo1 para la ESP32
//   nodered/settings.js         credentialSecret y hash de admin
//   nodered/flows.json          flujo del panel (copia de flujo-invernadero.json)
//   nodered/flows_cred.json     contraseña de panel cifrada para el nodo del broker

const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { execFileSync, execSync } = require('child_process');

const RAIZ = path.resolve(__dirname, '..');
const ruta = (...p) => path.join(RAIZ, ...p);
const REGENERAR = process.argv.includes('--regenerar');
const WIN = process.platform === 'win32';

function aleatoria(n) {
  const abc = 'ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789';
  return Array.from(crypto.randomBytes(n), (b) => abc[b % abc.length]).join('');
}

function existe(p) { return fs.existsSync(p); }

function escribir(p, contenido, privado) {
  fs.writeFileSync(p, contenido);
  if (privado && !WIN) fs.chmodSync(p, 0o600);
  console.log('  creado ' + path.relative(RAIZ, p));
}

// ---------- mosquitto_passwd ----------
function buscarMosquittoPasswd() {
  const nombre = WIN ? 'mosquitto_passwd.exe' : 'mosquitto_passwd';
  const candidatos = WIN
    ? [path.join(process.env.ProgramFiles || 'C:\\Program Files', 'mosquitto', nombre),
       path.join(process.env['ProgramFiles(x86)'] || 'C:\\Program Files (x86)', 'mosquitto', nombre)]
    : ['/opt/homebrew/opt/mosquitto/bin/' + nombre, '/usr/local/opt/mosquitto/bin/' + nombre,
       '/opt/homebrew/bin/' + nombre, '/usr/local/bin/' + nombre, '/usr/bin/' + nombre];
  for (const c of candidatos) if (existe(c)) return c;
  try {
    const r = execSync(WIN ? 'where mosquitto_passwd' : 'command -v mosquitto_passwd', { encoding: 'utf8' });
    return r.split(/\r?\n/)[0].trim();
  } catch (e) {
    throw new Error('No encontré mosquitto_passwd. Instala Mosquitto y vuelve a correr el setup.');
  }
}

// ---------- bcrypt (viene con Node-RED) ----------
function cargarBcrypt() {
  const raizGlobal = execSync('npm root -g', { encoding: 'utf8' }).trim();
  const opciones = [
    path.join(raizGlobal, 'node-red', 'node_modules', 'bcryptjs'),
    path.join(raizGlobal, 'bcryptjs'),
  ];
  for (const o of opciones) if (existe(o)) return require(o);
  throw new Error('No encontré bcryptjs. Instala Node-RED (npm install -g node-red) y vuelve a correr el setup.');
}

// ---------- Cifrado de credenciales igual que Node-RED (aes-256-ctr, clave = sha256(credentialSecret)) ----------
function cifrarCredenciales(secreto, credenciales) {
  const clave = crypto.createHash('sha256').update(secreto).digest();
  const iv = crypto.randomBytes(16);
  const cifrador = crypto.createCipheriv('aes-256-ctr', clave, iv);
  return { $: iv.toString('hex') + cifrador.update(JSON.stringify(credenciales), 'utf8', 'base64') + cifrador.final('base64') };
}

// ---------- credenciales.txt ----------
function leerCredenciales() {
  const c = {};
  if (existe(ruta('credenciales.txt'))) {
    for (const linea of fs.readFileSync(ruta('credenciales.txt'), 'utf8').split(/\r?\n/)) {
      const i = linea.indexOf('=');
      if (i > 0) c[linea.slice(0, i).trim()] = linea.slice(i + 1).trim();
    }
  }
  return c;
}

function main() {
  console.log('Configurando el proyecto en ' + RAIZ);
  let cred = REGENERAR ? {} : leerCredenciales();
  let nuevas = false;
  for (const [usuario, largo] of [['nodo1', 28], ['panel', 28], ['admin', 20]]) {
    if (!cred[usuario]) { cred[usuario] = aleatoria(largo); nuevas = true; }
  }
  if (nuevas || !existe(ruta('credenciales.txt'))) {
    escribir(ruta('credenciales.txt'),
      '# Contraseñas locales del invernadero. NO subir al repo.\n' +
      Object.entries(cred).map(([k, v]) => `${k}=${v}`).join('\n') + '\n', true);
  }

  // Broker
  const passwordfile = ruta('broker', 'passwordfile');
  if (REGENERAR || nuevas || !existe(passwordfile)) {
    const mp = buscarMosquittoPasswd();
    if (existe(passwordfile)) fs.unlinkSync(passwordfile);
    execFileSync(mp, ['-c', '-b', passwordfile, 'nodo1', cred.nodo1], { stdio: 'ignore' });
    execFileSync(mp, ['-b', passwordfile, 'panel', cred.panel], { stdio: 'ignore' });
    if (!WIN) fs.chmodSync(passwordfile, 0o600);
    console.log('  creado broker/passwordfile (usuarios nodo1 y panel)');
  }
  fs.mkdirSync(ruta('broker', 'datos'), { recursive: true });
  fs.mkdirSync(ruta('datos'), { recursive: true });

  // Firmware
  const secrets = ruta('firmware', 'secrets.h');
  if (REGENERAR || nuevas || !existe(secrets)) {
    let s = fs.readFileSync(ruta('firmware', 'secrets.example.h'), 'utf8');
    s = s.replace(/^\/\/ Copia este archivo.*$/m, '// Generado por scripts/configurar.js. NO subir al repo.');
    s = s.replace('#define SECRET_MQTT_PASS ""', `#define SECRET_MQTT_PASS "${cred.nodo1}"`);
    escribir(secrets, s, true);
  }

  // Node-RED
  const settings = ruta('nodered', 'settings.js');
  let secreto;
  if (REGENERAR || nuevas || !existe(settings)) {
    const bcrypt = cargarBcrypt();
    secreto = crypto.randomBytes(32).toString('hex');
    let s = fs.readFileSync(ruta('nodered', 'settings.example.js'), 'utf8');
    s = s.replace(/^\/\/ Plantilla.*$/m, '// Generado por scripts/configurar.js. NO subir al repo (tiene el hash de admin).');
    s = s.replace(/credentialSecret: "[^"]*"/, `credentialSecret: "${secreto}"`);
    s = s.replace(/password: "HASH_BCRYPT[^"]*"/, `password: "${bcrypt.hashSync(cred.admin, 8)}"`);
    escribir(settings, s, true);
  } else {
    const m = fs.readFileSync(settings, 'utf8').match(/credentialSecret:\s*"([^"]+)"/);
    secreto = m && m[1];
  }

  const flows = ruta('nodered', 'flows.json');
  const flowsCred = ruta('nodered', 'flows_cred.json');
  if (REGENERAR || nuevas || !existe(flows) || !existe(flowsCred)) {
    if (!secreto) throw new Error('nodered/settings.js no tiene credentialSecret; corre con --regenerar.');
    const flujo = JSON.parse(fs.readFileSync(ruta('nodered', 'flujo-invernadero.json'), 'utf8'));
    const brokers = flujo.filter((n) => n.type === 'mqtt-broker');
    const creds = {};
    for (const b of brokers) creds[b.id] = { user: 'panel', password: cred.panel };
    escribir(flows, JSON.stringify(flujo, null, 1));
    escribir(flowsCred, JSON.stringify(cifrarCredenciales(secreto, creds), null, 4), true);
  }

  console.log('Listo. Contraseñas en credenciales.txt (usuario admin para el editor de Node-RED).');
}

try {
  main();
} catch (e) {
  console.error('ERROR: ' + e.message);
  process.exit(1);
}

// Plantilla: copia como settings.js y llena credentialSecret y el hash de admin.
module.exports = {
    uiHost: "127.0.0.1",   // el editor solo se abre desde esta Mac
    uiPort: 1880,
    flowFile: "flows.json",
    functionExternalModules: true,   // permite usar fs en los nodos function (CSV)
    credentialSecret: "CAMBIA_ESTO_POR_UNA_CADENA_LARGA_ALEATORIA",
    adminAuth: {
        type: "credentials",
        users: [{ username: "admin", password: "HASH_BCRYPT (genéralo con: node-red admin hash-pw)", permissions: "*" }]
    },
    logging: { console: { level: "info", metrics: false, audit: false } },
    editorTheme: { projects: { enabled: false } }
};

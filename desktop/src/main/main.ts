import { app, BrowserWindow, shell } from "electron";
import path from "path";
import { EngineManager } from "./engine-manager";
import { registerIpcHandlers } from "./ipc-handlers";

let window: BrowserWindow | null = null;
let engine: EngineManager | null = null;

// Cree la fenetre de l'application et le gestionnaire du moteur.
function createWindow(): void {
  window = new BrowserWindow({
    width: 1280,
    height: 800,
    minWidth: 960,
    minHeight: 640,
        // Securite : la page n'a pas acces a Node.js ; elle ne voit que
        // l'API limitee du preload (window.fileEngine).
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      preload: path.join(__dirname, "..", "preload", "index.js")
    }
  });

    // Chaque evenement du moteur est envoye a la fenetre sur le canal "engine:event".
    // Une erreur (moteur introuvable, diagnostic) devient un evenement "error".
  engine = new EngineManager(
    (event) => window?.webContents.send("engine:event", event),
    (error) => {
      console.error(error.message);
      window?.webContents.send("engine:event", {
        request_id: "",
        event: "error",
        message: error.message
      });
    }
  );
  registerIpcHandlers(engine);

  window.webContents.setWindowOpenHandler(({ url }) => {
    shell.openExternal(url);
    return { action: "deny" };
  });

    // En developpement : page servie par Vite (rechargement a chaud).
    // Application installee : fichiers construits dans dist/.
  if (!app.isPackaged) {
    void window.loadURL("http://localhost:5173");
  } else {
    void window.loadFile(path.join(__dirname, "..", "..", "dist", "index.html"));
  }

  window.on("closed", () => {
    window = null;
  });
}

// Au demarrage d'Electron : ouvrir la fenetre.
app.whenReady().then(() => {
  createWindow();
  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

// Toutes les fenetres fermees : arreter le moteur puis quitter (sauf macOS).
app.on("window-all-closed", () => {
  engine?.stop();
  if (process.platform !== "darwin") app.quit();
});

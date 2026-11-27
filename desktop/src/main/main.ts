import { app, BrowserWindow, shell } from "electron";
import path from "path";
import { EngineManager } from "./engine-manager";
import { registerIpcHandlers } from "./ipc-handlers";

let window: BrowserWindow | null = null;
let engine: EngineManager | null = null;

function createWindow(): void {
  window = new BrowserWindow({
    width: 1280,
    height: 800,
    minWidth: 960,
    minHeight: 640,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      preload: path.join(__dirname, "..", "preload", "index.js")
    }
  });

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

  if (!app.isPackaged) {
    void window.loadURL("http://localhost:5173");
  } else {
    void window.loadFile(path.join(__dirname, "..", "..", "dist", "index.html"));
  }

  window.on("closed", () => {
    window = null;
  });
}

app.whenReady().then(() => {
  createWindow();
  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on("window-all-closed", () => {
  engine?.stop();
  if (process.platform !== "darwin") app.quit();
});

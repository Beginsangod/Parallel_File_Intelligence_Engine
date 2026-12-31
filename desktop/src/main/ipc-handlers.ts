import { ipcMain } from "electron";
import { EngineManager } from "./engine-manager";

// Canal "engine:send" : la fenetre (via le preload) envoie une commande,
// le processus principal la transmet au moteur et rend son requestId.
export function registerIpcHandlers(engine: EngineManager): void {
  ipcMain.handle("engine:send", (_event, command: unknown) => {
    const requestId = engine.send(command);
    return { requestId };
  });
}

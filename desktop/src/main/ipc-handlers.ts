import { ipcMain } from "electron";
import { EngineManager } from "./engine-manager";

export function registerIpcHandlers(engine: EngineManager): void {
  ipcMain.handle("engine:send", (_event, command: unknown) => {
    const requestId = engine.send(command);
    return { requestId };
  });
}

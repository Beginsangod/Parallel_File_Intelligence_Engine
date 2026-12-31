import { useState } from "react";
import { Sidebar } from "./components/Sidebar";
import { EngineProvider } from "./engine/EngineContext";
import { Dashboard } from "./pages/Dashboard";
import { Explorer } from "./pages/Explorer";
import { Search } from "./pages/Search";
import { Monitor } from "./pages/Monitor";
import { Reports } from "./pages/Reports";

type Page = "Dashboard" | "Explorer" | "Search" | "Monitor" | "Reports";

// Racine de l'interface : la barre de navigation et la page active.
// EngineProvider partage les travaux du moteur entre toutes les pages.
export default function App() {
  const [active, setActive] = useState<Page>("Dashboard");

  const page = {
    Dashboard: <Dashboard />,
    Explorer: <Explorer />,
    Search: <Search />,
    Monitor: <Monitor />,
    Reports: <Reports />
  }[active];

  return (
    <EngineProvider>
      <div className="flex min-h-screen bg-indigo-50/40">
        <Sidebar active={active} onChange={setActive} />
        {page}
      </div>
    </EngineProvider>
  );
}

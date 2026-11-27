import { useState } from "react";
import { Sidebar } from "./components/Sidebar";
import { Dashboard } from "./pages/Dashboard";
import { Explorer } from "./pages/Explorer";
import { Search } from "./pages/Search";
import { Monitor } from "./pages/Monitor";
import { Reports } from "./pages/Reports";

type Page = "Dashboard" | "Explorer" | "Search" | "Monitor" | "Reports";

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
    <div className="flex min-h-screen bg-slate-50">
      <Sidebar active={active} onChange={setActive} />
      {page}
    </div>
  );
}

type Page = "Dashboard" | "Explorer" | "Search" | "Monitor" | "Reports";

// Les pages de l'application, dans l'ordre du menu.
const items: Page[] = ["Dashboard", "Explorer", "Search", "Monitor", "Reports"];

interface SidebarProps {
  active: Page;
  onChange: (page: Page) => void;
}

// Menu de gauche : un bouton par page ; onChange change la page active.
export function Sidebar({ active, onChange }: SidebarProps) {
  return (
    <aside className="flex w-56 shrink-0 flex-col bg-indigo-950 p-4">
      <div className="mb-8 px-2">
        <div className="text-sm font-bold text-white">File Intelligence</div>
        <div className="mt-1 text-xs text-indigo-300">Engine desktop</div>
      </div>
      <nav className="space-y-1" aria-label="Navigation principale">
        {items.map((item) => (
          <button
            key={item}
            type="button"
            onClick={() => onChange(item)}
            className={`w-full rounded-md px-3 py-2 text-left text-sm ${
              active === item
                ? "bg-indigo-600 text-white"
                : "text-indigo-100 hover:bg-indigo-900"
            }`}
          >
            {item}
          </button>
        ))}
      </nav>
    </aside>
  );
}

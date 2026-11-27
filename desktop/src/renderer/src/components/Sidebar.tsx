type Page = "Dashboard" | "Explorer" | "Search" | "Monitor" | "Reports";

const items: Page[] = ["Dashboard", "Explorer", "Search", "Monitor", "Reports"];

interface SidebarProps {
  active: Page;
  onChange: (page: Page) => void;
}

export function Sidebar({ active, onChange }: SidebarProps) {
  return (
    <aside className="flex w-56 shrink-0 flex-col border-r border-slate-200 bg-white p-4">
      <div className="mb-8 px-2">
        <div className="text-sm font-bold text-slate-900">File Intelligence</div>
        <div className="mt-1 text-xs text-slate-500">Engine desktop</div>
      </div>
      <nav className="space-y-1" aria-label="Navigation principale">
        {items.map((item) => (
          <button
            key={item}
            type="button"
            onClick={() => onChange(item)}
            className={`w-full rounded-md px-3 py-2 text-left text-sm ${
              active === item
                ? "bg-slate-900 text-white"
                : "text-slate-700 hover:bg-slate-100"
            }`}
          >
            {item}
          </button>
        ))}
      </nav>
    </aside>
  );
}

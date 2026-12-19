import { createRoot } from "react-dom/client";
import "./styles/tokens.css";
import "./styles/base.css";
import "./styles/sakura-fx.css";
import "./styles/layout.css";
import "./styles/layout-responsive.css";
import "./styles/ui-controls.css";
import "./styles/ui-surfaces.css";
import "./styles/ui-forms.css";
import "./styles/ui-overlays.css";
import "./styles/page-auth.css";
import "./styles/page-overview.css";
import "./styles/page-messages.css";
import "./styles/page-composer.css";
import "./styles/page-workspace.css";
import "./styles/page-qzone.css";
import "./styles/page-system.css";
import { App } from "./app/App";

const container = document.getElementById("root");
if (!container) throw new Error("missing #root container");

createRoot(container).render(<App />);

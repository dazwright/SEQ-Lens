/**
 * Vite / React 19 entry point mounting the SEQ Lens Web Studio into `#root`.
 */
import { createRoot } from 'react-dom/client';
import App from './App.tsx';
import './index.css';

createRoot(document.getElementById('root')!).render(<App />);

import { Input } from "../../components/Controls";
import { searchFaces } from "../../data/faces";

export function FacePicker({
  query,
  onQueryChange,
  onSelect,
}: {
  query: string;
  onQueryChange: (value: string) => void;
  onSelect: (name: string) => void;
}) {
  const panelFaces = searchFaces(query).slice(0, 80);

  return (
    <div className="picker-panel" id="face-picker">
      <Input
        type="search"
        value={query}
        onChange={(event) => onQueryChange(event.target.value)}
        onKeyDown={(event) => {
          if (event.key === "Enter") event.preventDefault();
        }}
        placeholder="搜索表情"
        aria-label="搜索表情"
      />
      {panelFaces.length === 0 ? (
        <span className="faint">没有这个表情</span>
      ) : (
        <div className="face-grid">
          {panelFaces.map((face) => (
            <button
              type="button"
              className="face-option"
              key={face.id}
              aria-label={face.name}
              onClick={() => onSelect(face.name)}
            >
              {face.mark && <span aria-hidden="true">{face.mark}</span>}
              <span>{face.name}</span>
            </button>
          ))}
        </div>
      )}
    </div>
  );
}

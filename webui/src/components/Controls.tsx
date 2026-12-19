import { ChevronDown } from "lucide-react";
import { forwardRef, useId, type ButtonHTMLAttributes, type InputHTMLAttributes, type ReactNode, type TextareaHTMLAttributes } from "react";

export type ButtonProps = ButtonHTMLAttributes<HTMLButtonElement>;

export const Button = forwardRef<HTMLButtonElement, ButtonProps>(function Button(
  { type = "button", className, ...props },
  ref,
) {
  return <button ref={ref} type={type} className={className ? `btn ${className}` : "btn"} {...props} />;
});

export const Input = forwardRef<HTMLInputElement, InputHTMLAttributes<HTMLInputElement>>(function Input(
  { className, ...props },
  ref,
) {
  return <input ref={ref} className={className ? `ui-input ${className}` : "ui-input"} {...props} />;
});

export const Textarea = forwardRef<HTMLTextAreaElement, TextareaHTMLAttributes<HTMLTextAreaElement>>(function Textarea(
  { className, ...props },
  ref,
) {
  return <textarea ref={ref} className={className ? `ui-textarea ${className}` : "ui-textarea"} {...props} />;
});

export type SelectOption = { value: string; label: string };

export function Select({
  label,
  value,
  options,
  onValueChange,
  disabled,
}: {
  label: string;
  value: string;
  options: SelectOption[];
  onValueChange: (value: string) => void;
  disabled?: boolean;
}) {
  const id = useId();
  return (
    <div className="field">
      <label className="field-label" htmlFor={id}>
        {label}
      </label>
      <div className="ui-select-wrap">
        <select
          id={id}
          className="ui-select"
          value={value}
          disabled={disabled}
          onChange={(event) => onValueChange(event.target.value)}
        >
          {options.map((option) => (
            <option key={option.value} value={option.value}>
              {option.label}
            </option>
          ))}
        </select>
        <ChevronDown size={15} className="ui-select-chevron" aria-hidden="true" />
      </div>
    </div>
  );
}

export function Tabs<T extends string>({
  value,
  options,
  onValueChange,
  disabled,
  className,
  "aria-label": ariaLabel,
}: {
  value: T;
  options: { value: T; label: string }[];
  onValueChange: (value: T) => void;
  disabled?: boolean;
  className?: string;
  "aria-label": string;
}) {
  return (
    <div className={className ? `ui-tabs ${className}` : "ui-tabs"} role="group" aria-label={ariaLabel}>
      {options.map((option) => (
        <button
          key={option.value}
          type="button"
          className="ui-tab"
          aria-pressed={option.value === value}
          disabled={disabled}
          onClick={() => onValueChange(option.value)}
        >
          {option.label}
        </button>
      ))}
    </div>
  );
}

export function Switch({
  label,
  checked,
  onChange,
  disabled,
}: {
  label: string;
  checked: boolean;
  onChange: (checked: boolean) => void;
  disabled?: boolean;
}) {
  const id = useId();
  return (
    <label className="ui-switch" htmlFor={id}>
      <input
        id={id}
        type="checkbox"
        role="switch"
        checked={checked}
        disabled={disabled}
        onChange={(event) => onChange(event.target.checked)}
      />
      <span className="ui-switch-track" aria-hidden="true" />
      <span>{label}</span>
    </label>
  );
}

export function Checkbox({
  label,
  description,
  checked,
  onChange,
  disabled,
}: {
  label: string;
  description?: string;
  checked: boolean;
  onChange: (checked: boolean) => void;
  disabled?: boolean;
}) {
  const id = useId();
  return (
    <label className="ui-checkbox" htmlFor={id}>
      <input
        id={id}
        type="checkbox"
        checked={checked}
        disabled={disabled}
        onChange={(event) => onChange(event.target.checked)}
      />
      <span className="ui-checkbox-text">
        <strong>{label}</strong>
        {description && <span className="field-hint">{description}</span>}
      </span>
    </label>
  );
}

export function FileButton({
  className,
  children,
}: {
  className?: string;
  children: ReactNode;
}) {
  return <label className={className ? `btn file-btn ${className}` : "btn file-btn"}>{children}</label>;
}

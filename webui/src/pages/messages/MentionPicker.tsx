import { useEffect, useState } from "react";
import { api } from "../../api/endpoints";
import { describeError, isAbort } from "../../api/client";
import { Input } from "../../components/Controls";
import { atLabel } from "../../utils/format";
import type { MemberState } from "./types";

export function MentionPicker({
  peer,
  query,
  onQueryChange,
  onSelect,
}: {
  peer: string;
  query: string;
  onQueryChange: (value: string) => void;
  onSelect: (qq: string, name: string) => void;
}) {
  const [memberState, setMemberState] = useState<MemberState | null>(null);

  useEffect(() => {
    const controller = new AbortController();
    setMemberState({ peer, items: [], error: null, loading: true });
    api
      .groupMembers(peer, controller.signal)
      .then((result) =>
        setMemberState((state) =>
          state?.peer === peer ? { peer, items: result.members, error: null, loading: false } : state,
        ),
      )
      .catch((error: unknown) => {
        if (isAbort(error)) return;
        setMemberState({ peer, items: [], error: describeError(error), loading: false });
      });
    return () => controller.abort();
  }, [peer]);

  const keyword = query.trim().toLowerCase();
  const knownMembers = memberState && memberState.peer === peer ? memberState.items : [];
  const visibleMembers = knownMembers.filter(
    (member) =>
      !keyword || member.name.toLowerCase().includes(keyword) || member.user_id.includes(keyword),
  );
  const showEveryone = !keyword || "全体成员".includes(keyword);

  return (
    <div className="picker-panel" id="mention-picker">
      <Input
        type="search"
        value={query}
        onChange={(event) => onQueryChange(event.target.value)}
        onKeyDown={(event) => {
          if (event.key === "Enter") event.preventDefault();
        }}
        placeholder="搜索成员"
        aria-label="搜索成员"
      />
      <div className="mention-list">
        {showEveryone && (
          <button type="button" className="mention-option" onClick={() => onSelect("all", "全体成员")}>
            @全体成员
          </button>
        )}
        {memberState?.loading && memberState.peer === peer && <span className="faint">正在加载成员</span>}
        {memberState?.error && memberState.peer === peer && <span className="faint">{memberState.error}</span>}
        {visibleMembers.map((member) => (
          <button
            type="button"
            className="mention-option"
            key={member.user_id}
            onClick={() => onSelect(member.user_id, member.name)}
          >
            <span>{atLabel(member.user_id, member.name)}</span>
            <span className="faint">{member.user_id}</span>
          </button>
        ))}
        {!memberState?.loading && visibleMembers.length === 0 && !showEveryone && (
          <span className="faint">没有匹配的成员</span>
        )}
      </div>
    </div>
  );
}

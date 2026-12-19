import { Plus } from "lucide-react";
import type { Endpoint } from "../../api/types";
import { Button } from "../../components/Controls";
import { EmptyState } from "../../components/States";
import { Panel, Tag } from "../../components/Ui";
import { MAX_ENDPOINTS, endpointTarget, typeLabel } from "../../utils/endpoints";

export function EndpointList({
  endpoints,
  selected,
  onSelect,
  onAdd,
}: {
  endpoints: Endpoint[];
  selected: number;
  onSelect: (index: number) => void;
  onAdd: () => void;
}) {
  return (
    <div className="network-list-col">
      <Panel
        title="端点列表"
        description={`${endpoints.length} / ${MAX_ENDPOINTS} 个`}
        actions={
          <Button
            className="btn-secondary btn-sm"
            onClick={onAdd}
            disabled={endpoints.length >= MAX_ENDPOINTS}
          >
            <Plus size={14} aria-hidden="true" />
            添加
          </Button>
        }
        bodyClassName="tight"
      >
        {endpoints.length === 0 ? (
          <EmptyState
            title="没有端点"
            description="没有端点时 QQNT 不会监听任何 OneBot 端口。添加一个端点后保存。"
          />
        ) : (
          <div>
            {endpoints.map((item, index) => (
              <button
                key={`${item.name}-${index}`}
                type="button"
                className="endpoint-row"
                aria-current={index === selected}
                onClick={() => onSelect(index)}
              >
                <span className="endpoint-row-main">
                  <span className="endpoint-row-title">
                    <span>{item.name || "未命名"}</span>
                    {item.enabled === false && <Tag>已停用</Tag>}
                  </span>
                  <span className="endpoint-row-sub">
                    {typeLabel(item.type)} · {endpointTarget(item)}
                  </span>
                </span>
                {item.access_token_set && <Tag>令牌</Tag>}
              </button>
            ))}
          </div>
        )}
      </Panel>
    </div>
  );
}

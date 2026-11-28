from fastapi import APIRouter, Depends

from bobby.api.deps import StateDep, require_device_key
from bobby.domain.contract import SyncRequest, SyncResponse

router = APIRouter(tags=["device"], dependencies=[Depends(require_device_key)])


@router.post("/device/sync")
async def sync(request: SyncRequest, state: StateDep) -> SyncResponse:
    hub = state.hub
    hub.ensure_device(request.device_id)
    hub.ingest(request.events)
    return SyncResponse(commands=hub.drain(), status=hub.status())

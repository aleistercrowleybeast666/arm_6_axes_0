# PC path storage protocol

ASCII lines, 115200 8N1 on the existing debug UART. No new transport or automatic motor action.
Names: 5..31 ASCII characters, `[A-Za-z0-9_-]+.bin`; no slash, whitespace or overwrite.
Numbers are unsigned decimal except CRC/model fields (hexadecimal, without `0x`).

- `path model`: PATHMODEL compiled model hash, supported periods and size. `geometry_confirmed=0` is deliberate.
- `path list OFFSET`: PATHL revision/total/mounted/offset/next plus n0/a0, n1/a1, n2/a2; end=1 ends the response. Four builtin entries first (home/small/medium/large), then custom. next==total ends listing. Restart listing if revision changes. Availability is not permission to execute.
- `path refresh`: queues a scan, PATHU pending ticket, then PATHDONE.
- `path info NAME` or `path info builtin N`: queues full header, model, file length and payload CRC verification. Home (N=0) has no file and returns PATHINFO immediately.
- `path import begin NAME TOTAL_BYTES CRC32`: reserves the shared arena as IMPORT, without touching FAT. Returns PATHU active=1, id, next=0. CRC32 is standard reflected IEEE of the entire original A6TR file.
- `path import data ID OFFSET HEX`: maximum 16 decoded bytes, strict next-offset sequence. PATHU next is the accepted offset. A lost ACK may be resolved with path status; duplicate data is not accepted as new bytes.
- `path import finish ID`: requires exact total, full-file CRC, valid A6TR v1/header CRC/model/period/count and payload CRC. Transfers exclusive arena to STORAGE_IMPORT and returns pending ticket. This is NOT disk success.
- `path import abort ID`: releases only active, uncommitted RAM import. Once finish queued, it does not roll back StorageTask.
- `path status`: PATHU result/active/id/next/total/pending/last/name. `name` is the last completed filename, not an echo of begin.
- `path execute NAME`: PATHEXEC accepted=0 reason=six_axis_execution_unavailable motion_sent=0. This interface never routes to PID or dispatches six-axis motion, even on an apparently ready snapshot.

StorageTask alone creates a new same-directory .tmp, writes/syncs/closes, rereads and validates, then renames to requested .bin. Existing .bin or .tmp is refused. Runtime failure attempts cleanup of its own new .tmp; a power interruption may leave .tmp, never an intentionally overwritten existing file. Repeated import cannot replace data.

PATHDONE contains ticket, op, result, name, count, period_us, model, payload_crc, motion_validated=0. op=1 scan, 7 import, 8 info. Only matching PATHDONE result=0 confirms a successful operation. Header/CRC/model matching certifies format, NOT real robot geometry, trajectory dynamics or collision safety. Existing future execution loading must still revalidate runtime limits.

Result enumeration: 0 OK; 1 bad format; 2 unsupported version; 3 CRC; 4 wrong compiled model; 5 buffer full; 6 limit; 7 busy (includes existing name); 8 IO error; 9 not ready; 10 invalid name; 11 list full; 12 aborted.

No received upload data for 30 seconds, loss of disabled/idle state, or UART receive failure cancels uncommitted upload. Buffer remains owned by StorageTask after commit until its completion. File uploads never arm or enable a motor. Maximum 4096 samples, 12 bytes/sample and 40-byte header; fixed 10/20/40ms periods. No second 49KiB RAM buffer is allocated. Tested with host mock storage, not a physical TF card.

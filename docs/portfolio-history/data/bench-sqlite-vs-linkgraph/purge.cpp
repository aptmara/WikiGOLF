// 指定ファイルの OS キャッシュを破棄する試み: FILE_FLAG_NO_BUFFERING で開き直して 1 セクタ読む。
// （キャッシュ済みのファイルを非バッファ I/O で開くと、NTFS がそのファイルのキャッシュ済みページを破棄する）
// 使い方: purge <ファイル>
#include <windows.h>
#include <cstdio>
int main(int argc, char **argv) {
  HANDLE h = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_NO_BUFFERING, nullptr);
  if (h == INVALID_HANDLE_VALUE) { std::printf("open failed %lu\n", GetLastError()); return 1; }
  void *buf = VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT, PAGE_READWRITE);
  DWORD n = 0;
  ReadFile(h, buf, 4096, &n, nullptr);
  CloseHandle(h);
  std::printf("purge ok (%lu bytes)\n", n);
  return 0;
}

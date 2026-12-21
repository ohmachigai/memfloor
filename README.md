# memfloor

Linux ホスト全体のメモリ使用率が 25% に近づくよう、不足分だけを匿名メモリとして保持します。他のプロセスだけで 25% を超えると保持分を解放します。起動直後と、その後は原則 10 秒ごとに調整します。

## A1 インスタンスに導入する

Oracle Cloud の Ampere A1（AArch64）を想定しています。Linux の `/proc/meminfo` に MemAvailable があり、systemd で起動する VM で使用してください。C++11 と POSIX API を使い、CPU 固有の命令や固定ページサイズには依存しません。x86_64 でもビルドできます。BSD と macOS には対応していません。

Ubuntu / Debian では `sudo apt install git make g++`、Oracle Linux 8/9 では `sudo dnf install git make gcc-c++` でビルド環境を用意します。リポジトリにアクセスできる GitHub アカウントで以下を実行します。SSH を設定済みなら SSH URL でも取得できます。

```sh
git clone https://github.com/ohmachigai/memfloor.git
cd memfloor
./install.sh
sudo ./verify.sh
```

GitHub の画面から ZIP を取得して展開した場合は、そのディレクトリで `sh install.sh` と `sudo sh verify.sh` を実行できます。導入時にローカルでコンパイルし、確保予定量を表示してから sudo でバイナリとユニットを配置し、自動起動を有効にして直ちに起動します。同じ手順で更新できます。確保予定量だけを確認するには `make && ./memfloor --check` を実行します。

## 調整方法

- 総量を T、MemAvailable を A とし、使用率を (T − A) / T と定義します。ページキャッシュの一部は利用可能な容量に含まれます。OCI の監視値と一致する保証はありません。
- 現在の保持量を H とすると、次の保持量は `clamp(H + ceil(T/4) − (T − A), 0, ceil(T/4))` を 1 MiB 単位で切り上げた値です。計算の単位は KiB です。使用量には H も含まれるため、目標に達した時点では H を維持します。
- 例えば T が 24 GiB で他の使用量が 2 GiB なら、約 4 GiB を保持します。他の使用量が 5 GiB に増えると約 1 GiB に縮小します。
- mmap 後に各ページへ書き込み、縮小時には munmap で返します。ページサイズは sysconf で取得します。mlock は使いません。スワップ、測定誤差、負荷の急変、再起動、測定間隔によって一時的に 25% を下回る場合があります。
- メモリ不足時に他の処理を優先するため OOMScoreAdjust を 900 に設定します。急激な負荷上昇時には解放が間に合わず、他のプロセスを含めて OOM が起きる可能性があります。ホストとメモリ上限が異なるコンテナでは使用しないでください。

## 自動復旧と検証

systemd は multi-user.target で本サービスを起動します。正常終了、異常終了、SIGKILL の後は Restart=always で 5 秒後に再起動を試みます。起動回数の制限は無効です。統計が不正な場合や mmap が失敗した場合は、プロセスを終了して全領域を返します。原因が残ると再試行が続くため、ログを確認してください。

毎回の調整後に systemd に WATCHDOG=1 を送ります。60 秒間通知が途絶えると systemd が復旧を試みます。管理者による stop、サービスの無効化、OS 自体の停止や回復不能な障害は対象外です。

### 稼働中の確認

```sh
sudo systemd-analyze verify /etc/systemd/system/memfloor.service
sudo ./verify.sh
sudo journalctl -b -u memfloor.service -n 30 --no-pager
systemctl show memfloor.service -p MainPID -p NRestarts -p WatchdogTimestamp
```

verify.sh は自動起動設定、稼働状態、実行ファイルを確認し、RSS とホストの使用率を表示します。内部で呼ぶ --check は別プロセスなので held は 0 で、target はその時点の追加必要量です。起動直後は 10 秒以上待って再確認してください。

### 強制終了とハングの試験

次の試験は memfloor だけを一時的に停止させます。余裕のある時間帯に実行します。

```sh
sudo ./verify.sh crash
sudo ./verify.sh hang
```

crash は SIGKILL、hang は SIGSTOP を送ります。それぞれ 35 秒、120 秒以内に新しい PID が現れ、さらに 12 秒間同じ PID で稼働すれば成功です。失敗した場合はログを確認し、必要に応じて `sudo systemctl restart memfloor` で復旧します。

### OS 再起動の試験

1. `cat /proc/sys/kernel/random/boot_id` の出力を記録し、`sudo ./verify.sh` が成功することを確認します。
2. 他のサービスも停止してよい時に `sudo systemctl reboot` を実行します。SSH が切断されます。
3. 再接続して boot_id が変わったことを確認します。手動でサービスを起動せず、リポジトリ内で `sudo ./verify.sh` を実行します。
4. `sudo journalctl -b -u memfloor.service` で今回の起動ログを確認し、10 秒以上待って再度 RSS と使用率を確認します。

### 開発用テスト

Python 3 を用意して `make test` を実行します。約 30 秒かかります。模擬統計を使用し、実際に最大 24 MiB の領域を確保します。目標値の境界、収束、実 RSS の増減、10 秒の周期、統計の消失、SIGKILL と再実行、アドレス空間の制限による確保失敗を検査します。systemd の復旧動作は上記の実機試験で確認します。

## 停止と削除

- 一時停止には `sudo systemctl stop memfloor` を使います。次の起動時には再開します。
- 自動起動も止める場合は `sudo systemctl disable --now memfloor` を使います。
- 削除する場合はリポジトリ内で `sudo make uninstall` を実行します。対象は /usr/local/bin/memfloor と /etc/systemd/system/memfloor.service です。

# Releasing an update / Güncelleme yayımlamak

English first, Türkçe aşağıda. Everything here runs with Python 3 on Windows, macOS or Linux, from the repository folder.

## English

Devices check GitHub once a day (and when you open **Account > Settings**). When a newer release is found, the menu shows a short notice and **Account > Settings > frieNDS update** offers to install it. The device only installs a release whose `latest.json` is signed with your release key and whose zip matches the SHA-256 written in it.

### Once

```sh
python source/tools/release.py fill GITHUB_USER PATREON_NAME "Full Name" CONTACT_EMAIL City DISCORD_CODE
python source/tools/release.py keygen
```

`keygen` writes the secret key to `frieNDS-release.key` and the public key into `themes/frieNDS/device/update.conf`.

> **Keep `frieNDS-release.key` private and backed up** (for example on a USB stick and in a password manager). Never commit or share it; `.gitignore` already leaves it out. If someone gets it, they can push updates to every device. If you lose it, devices cannot update anymore and people have to install the next version by hand.

### Every release

1. Test on the real device.
2. Write the changes in `CHANGELOG.md`.
3. Build:
   ```sh
   python source/tools/release.py build 3.4 --notes-en "Faster menus" --notes-tr "Daha hızlı menüler"
   ```
   This writes `themes/frieNDS/version.txt` and makes `dist/frieNDS-3.4.zip`, `dist/latest.json` and `dist/latest.json.sig`.
4. Commit and push (the version file changed).
5. On GitHub: **Releases > Draft a new release**, tag `v3.4`, attach the **three files** from `dist/`, publish it and keep **Set as the latest release** ticked.

Devices pick it up within a day. If something goes wrong after an update, `python3 /storage/.config/frieNDS/sync.py update-rollback` on the device brings back the previous version.

## Türkçe

Cihazlar GitHub'ı günde bir kez (ve **Hesap > Ayarlar** açılınca) denetler. Yeni sürüm bulununca menüde kısa bir bildirim çıkar ve **Hesap > Ayarlar > frieNDS güncellemesi** satırından kurulur. Cihaz yalnız `latest.json` dosyası senin anahtarınla imzalanmış ve zip'i içindeki SHA-256 ile tutan bir sürümü kurar.

### Bir kez

```sh
python source/tools/release.py fill GITHUB_ADIN PATREON_ADIN "Ad Soyad" EPOSTA Şehir DISCORD_KODU
python source/tools/release.py keygen
```

`keygen` gizli anahtarı `frieNDS-release.key` dosyasına, açık anahtarı `themes/frieNDS/device/update.conf` içine yazar.

> **`frieNDS-release.key` dosyasını gizli tut ve yedekle** (örneğin bir USB bellekte ve parola yöneticisinde). Asla commit etme, kimseyle paylaşma; `.gitignore` onu zaten dışarıda bırakıyor. Biri ele geçirirse bütün cihazlara güncelleme gönderebilir. Kaybedersen cihazlar artık güncellenemez, sonraki sürümü herkes elle kurmak zorunda kalır.

### Her sürümde

1. Gerçek cihazda dene.
2. Değişiklikleri `CHANGELOG.md` dosyasına yaz.
3. Paketi üret:
   ```sh
   python source/tools/release.py build 3.4 --notes-en "Faster menus" --notes-tr "Daha hızlı menüler"
   ```
   Bu, `themes/frieNDS/version.txt` dosyasını yazar ve `dist/frieNDS-3.4.zip`, `dist/latest.json`, `dist/latest.json.sig` üretir.
4. Commit et ve gönder (sürüm dosyası değişti).
5. GitHub'da: **Releases > Draft a new release**, etiket `v3.4`, `dist/` içindeki **üç dosyayı** ekle, yayımla; **Set as the latest release** işaretli kalsın.

Cihazlar bir gün içinde görür. Güncellemeden sonra sorun çıkarsa cihazda `python3 /storage/.config/frieNDS/sync.py update-rollback` önceki sürümü geri getirir.

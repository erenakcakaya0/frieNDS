# Trying frieNDS on a PC / PC'de denemek

English first, Türkçe aşağıda.

## English

frieNDS has two parts, and a PC can only run one of them easily:

| Part | PC | Real RG DS |
|---|---|---|
| **Theme** (`themes/frieNDS`: layouts, colours, icons, sounds) | Yes, in an EmulationStation that reads Batocera-style themes (formatVersion 7) | Yes |
| **Add-on** (`libfrieNDS.so`: cartridge animation, Account, bottom keyboard, vibration) | Not on Windows. It is a Linux library injected into ROCKNIX's EmulationStation. | Yes |

### Theme preview on Windows (RetroBat)

1. Install [RetroBat](https://www.retrobat.org/). It uses a Batocera-based EmulationStation.
2. Copy the `themes/frieNDS` folder into RetroBat's `emulationstation\.emulationstation\themes` folder (create `themes` if it is missing).
3. In EmulationStation open **Main menu > UI settings > Theme set** and choose **frieNDS**.
4. To see the three layouts, start EmulationStation windowed at these sizes (a shortcut with `--windowed --resolution W H` after the exe name):
   - `640 960`: tall, one window with two screens (ROCKNIX nightly / KWin)
   - `1920 480`: wide (ROCKNIX stable / Sway)
   - `640 480`: single screen

The Account icon, cartridge animation and keyboard will not appear in this preview; they come from the add-on.

### Everything on a PC (advanced, not verified by the author)

The author tested the whole thing on a Linux PC with a virtual two-screen display, using the x86 build of the library (`make x86/libfrieNDS.so` in `source/libfrieNDS`) preloaded into a Linux EmulationStation (`LD_PRELOAD`). A ROCKNIX x86_64 image in a virtual machine may also work, but this has not been tried. The most reliable test is the real device.

### Testing the account server without the device

`python3 source/server/selftest.py themes/frieNDS/device/server.conf YOUR_E-MAIL` runs on any PC with Python 3.

## Türkçe

frieNDS iki parçadır ve PC'de kolayca yalnız biri çalışır:

| Parça | PC | Gerçek RG DS |
|---|---|---|
| **Tema** (`themes/frieNDS`: düzenler, renkler, simgeler, sesler) | Evet; Batocera tarzı temaları (formatVersion 7) okuyan bir EmulationStation'da | Evet |
| **Eklenti** (`libfrieNDS.so`: kaset animasyonu, Hesap, alt ekran klavyesi, titreşim) | Windows'ta hayır. ROCKNIX'in EmulationStation'ına eklenen bir Linux kitaplığıdır. | Evet |

### Windows'ta tema önizlemesi (RetroBat)

1. [RetroBat](https://www.retrobat.org/) kur. Batocera tabanlı EmulationStation kullanır.
2. `themes/frieNDS` klasörünü RetroBat'in `emulationstation\.emulationstation\themes` klasörüne kopyala (`themes` yoksa oluştur).
3. EmulationStation'da **Ana menü > Arayüz ayarları > Tema seti** ile **frieNDS**'i seç.
4. Üç düzeni görmek için EmulationStation'ı pencere modunda şu boyutlarla başlat (exe adından sonra `--windowed --resolution G Y` yazan bir kısayolla):
   - `640 960`: dikey, iki ekranlı tek pencere (ROCKNIX nightly / KWin)
   - `1920 480`: yatay (ROCKNIX stable / Sway)
   - `640 480`: tek ekran

Hesap simgesi, kaset animasyonu ve klavye bu önizlemede görünmez; onlar eklentiden gelir.

### Her şey PC'de (ileri düzey, yazar doğrulamadı)

Yazar her şeyi, Linux bir PC'de sanal iki ekranla, kitaplığın x86 derlemesini (`source/libfrieNDS` içinde `make x86/libfrieNDS.so`) bir Linux EmulationStation'a `LD_PRELOAD` ile ekleyerek denedi. Sanal makinede ROCKNIX x86_64 imajı da çalışabilir ama denenmedi. En güvenilir deneme gerçek cihazdır.

### Hesap sunucusunu cihazsız denemek

`python3 source/server/selftest.py themes/frieNDS/device/server.conf EPOSTAN` Python 3 olan her PC'de çalışır.

## Second screen without a device / İkinci ekranı cihazsız denemek

The panel (`source/companion`) builds on a Linux PC with `make x86/frieNDS-companion` (needs SDL2). Start RetroArch with the mGBA core, your own copy of Pokémon Emerald (US) and `network_cmd_enable = "true"`, then run:

```sh
FRIENDS_THEME=themes/frieNDS FRIENDS_COMPANION_STAY=1 x86/frieNDS-companion --size 640x480
```

`--shot file.ppm --view 0..4` draws one frame into a file instead of opening a window.

Panel (`source/companion`), Linux bir PC'de `make x86/frieNDS-companion` ile derlenir (SDL2 gerekir). RetroArch'ı mGBA çekirdeği, kendi Pokémon Emerald (ABD) kopyan ve `network_cmd_enable = "true"` ile aç, sonra yukarıdaki komutu çalıştır.

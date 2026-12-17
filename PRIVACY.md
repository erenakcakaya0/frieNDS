# Privacy notice / Gizlilik bildirimi

English first, Türkçe aşağıda. This is a plain-language notice for a hobby project, not legal advice. <!-- Have a lawyer check it before the community grows. -->

## English

**Who is responsible:** Eren Akcakaya (friendsprojectemu@gmail.com), the person who runs the official frieNDS account server. If someone else runs their own server, they are responsible for that server.

**Without a server:** if `server.conf` is empty, frieNDS stores everything on your device only. Nothing is sent to the frieNDS server. The add-on still contacts public services for artwork and game info (libretro-thumbnails, libretro-database, Wikipedia) and, if you set it up, RetroAchievements.

**With an account server we store:**

| Data | Why | Where |
|---|---|---|
| E-mail address and password | Sign-in, one account per address, verification code, password reset | Google Firebase Authentication. The password is stored by Google; we cannot read it. |
| Name, avatar settings, friend list | Show your profile to you and your friends | Google Cloud Firestore |
| RetroAchievements user ID (not your password or key) | Proof that the account is yours, shown friends | Google Cloud Firestore |
| Verification codes (temporary) | E-mail and RetroAchievements checks, 15 minutes | Google Apps Script cache |

**Not stored on our server:** your RetroAchievements password and Web API key (they stay on your device), play times, settings, games, saves.

**Sent to others:** your e-mail address is used by Google to deliver verification codes and password resets (Gmail, Firebase). Names, avatars and RetroAchievements names are visible to friends who have you in their list. We do not sell data, show ads or track you.

**Your choices:** **Settings > Delete account** deletes your account and all of the data above from the server. You can also ask by e-mail. Unconfirmed sign-ups that never enter their code may be deleted by the server owner.

**Children:** please do not create an account if you are under 13 (or the age required where you live) without a parent's permission.

**Changes:** we will update this page if the service changes (for example when chat or rankings arrive) and say so in the release notes.

## Türkçe

Bu, bir hobi projesi için sade dille yazılmış bir bildirimdir; hukuki danışmanlık değildir.

**Sorumlu:** Eren Akcakaya (friendsprojectemu@gmail.com), resmî frieNDS hesap sunucusunu çalıştıran kişi. Başkası kendi sunucusunu çalıştırıyorsa o sunucudan o kişi sorumludur.

**Sunucusuz:** `server.conf` boşsa frieNDS her şeyi yalnız cihazında tutar; frieNDS sunucusuna hiçbir şey gönderilmez. Eklenti yine de resim ve oyun bilgisi için herkese açık hizmetlere (libretro-thumbnails, libretro-database, Wikipedia) ve kurduysan RetroAchievements'a bağlanır.

**Hesap sunucusunda tuttuklarımız:**

| Veri | Neden | Nerede |
|---|---|---|
| E-posta ve parola | Giriş, adres başına tek hesap, doğrulama kodu, parola sıfırlama | Google Firebase Authentication. Parolayı Google saklar; biz okuyamayız. |
| Ad, avatar ayarları, arkadaş listesi | Profilini sana ve arkadaşlarına göstermek | Google Cloud Firestore |
| RetroAchievements kullanıcı kimliği (parolan ya da anahtarın değil) | Hesabın senin olduğunu kanıtlamak, arkadaşlara göstermek | Google Cloud Firestore |
| Doğrulama kodları (geçici) | E-posta ve RetroAchievements doğrulaması, 15 dakika | Google Apps Script önbelleği |

**Sunucuda tutulmayanlar:** RetroAchievements parolan ve Web API anahtarın (cihazında kalır), oynama süreleri, ayarlar, oyunlar, kayıtlar.

**Başkalarına giden:** e-postan, doğrulama kodlarını ve parola sıfırlamayı ulaştırmak için Google tarafından (Gmail, Firebase) kullanılır. Ad, avatar ve RetroAchievements adın seni listesinde tutan arkadaşlara görünür. Veri satmıyoruz, reklam göstermiyoruz, seni izlemiyoruz.

**Seçeneklerin:** **Ayarlar > Hesabı sil** hesabını ve yukarıdaki verilerin tümünü sunucudan siler. E-postayla da isteyebilirsin. Kodunu hiç girmeyen onaysız kayıtlar sunucu sahibi tarafından silinebilir.

**Çocuklar:** 13 yaşından (ya da bulunduğun yerde gereken yaştan) küçüksen, ebeveyn izni olmadan hesap açma.

**Değişiklikler:** hizmet değişirse (örneğin sohbet ya da sıralama gelirse) bu sayfayı güncelleriz ve sürüm notlarında belirtiriz.

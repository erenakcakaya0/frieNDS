# Contributing to frieNDS / Katkı rehberi

English first, Türkçe aşağıda.

## English

Thank you for helping! frieNDS is a small hobby community, and testers matter most right now.

### Easy ways to help (no code needed)

- **Test on a real RG DS / RG DS Plus** and tell us what happens, good or bad.
- **Report bugs** with the [bug template](../../issues/new/choose). Include the logs it asks for. Never paste passwords, API keys or verification codes.
- **Fix a translation.** There are 10 languages. Native speakers are the best reviewers. Use the translation template, or edit the text in `source/languages.py` and send a pull request.
- **Share ideas** in [Discussions](../../discussions): avatar items, theme colours, features.

### Code and art

1. Open an issue or a discussion first for anything bigger than a small fix, so nobody works in vain.
2. Fork the repository (the license allows forks for this purpose), make a branch, change one thing at a time.
3. C code lives in `source/libfrieNDS`; keep it free of new dependencies and test it on a PC before you send it. Python is standard library only (`device/sync.py`). Code identifiers and comments are in English.
4. Keep the app light: the shelf must stay smooth and startup fast on the RG DS.
5. Send a pull request that says what changed and how you tested it.

### How contributions are licensed

frieNDS is source-available under the [frieNDS Source-Available License](LICENSE). By sending a contribution you agree to section 5 of that license: you wrote it (or have the right to share it), you keep your copyright, and you give the owner a perpetual, irrevocable, royalty-free license to use, modify, distribute and relicense it, including commercially and under open-source licenses. Do not send code, art or models that belong to someone else (for example Nintendo or Mii assets).

### Conduct

Be kind and patient. No harassment, no hate, no sharing of ROMs or BIOS files. Maintainers may remove comments and block people who break these rules.

### Security

Found a security problem (for example a way to link someone else's account)? Please do **not** open a public issue. Write to friendsprojectemu@gmail.com.

---

## Türkçe

Yardım ettiğin için teşekkürler! frieNDS küçük bir hobi topluluğu; şu an en değerli şey test edenler.

### Kolay yollar (kod gerekmez)

- **Gerçek RG DS / RG DS Plus'ta dene** ve iyi kötü ne olduğunu yaz.
- **Hata bildir**: [hata şablonu](../../issues/new/choose). İstediği günlükleri ekle. Parola, API anahtarı ya da doğrulama kodunu asla yapıştırma.
- **Çeviri düzelt.** 10 dil var; anadili olanlar en iyi denetleyicidir. Çeviri şablonunu kullan ya da `source/languages.py` içindeki metni düzenleyip çekme isteği gönder.
- **Fikir paylaş**: [Tartışmalar](../../discussions) bölümünde.

### Kod ve görsel

1. Küçük düzeltmeden büyük her şey için önce sorun ya da tartışma aç; kimsenin emeği boşa gitmesin.
2. Depoyu çatalla (lisans bu amaçla çatallamaya izin verir), bir dal aç, her seferinde tek şeyi değiştir.
3. C kodu `source/libfrieNDS` içindedir; yeni bağımlılık ekleme, göndermeden bilgisayarda dene. Python yalnız standart kitaplık (`device/sync.py`). Kod adları ve yorumlar İngilizce.
4. Uygulamayı hafif tut: RG DS'de kaset sırası akıcı, açılış hızlı kalmalı.
5. Neyi değiştirdiğini ve nasıl denediğini yazan bir çekme isteği gönder.

### Katkılar nasıl lisanslanır

frieNDS, [frieNDS Kaynağı Görülebilir Lisansı](LICENSE) altındadır. Katkı göndererek lisansın 5. maddesini kabul edersin: katkıyı kendin yazdın (ya da paylaşma hakkın var), telif hakkın sende kalır ve proje sahibine katkıyı kullanma, değiştirme, dağıtma ve yeniden lisanslama (ticari kullanım ve açık kaynak lisansları dahil) için süresiz, geri alınamaz, ücretsiz bir lisans verirsin. Başkasına ait kod, görsel ya da model (örneğin Nintendo ya da Mii varlıkları) gönderme.

### Davranış

Nazik ve sabırlı ol. Taciz, nefret ve ROM ya da BIOS paylaşımı yok. Bu kuralları bozan yorumlar silinebilir, kişiler engellenebilir.

### Güvenlik

Güvenlik açığı (örneğin başkasının hesabını bağlamanın bir yolu) buldun mu? Lütfen herkese açık sorun **açma**; friendsprojectemu@gmail.com adresine yaz.

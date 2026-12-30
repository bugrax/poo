"""Every user-visible string of the booklet, one table per language.

Keys are the same in every language (build_booklet.py checks this). Strings may hold simple HTML
(<b>, <i>, <br>) and {placeholders} filled in with str.format. To add a language, copy the 'en'
table, translate the values and build with --lang <code>.
"""

TEXT = {
    'en': dict(
        title='Poo assembly booklet',
        # cover
        cover_sub='A talking friend for your kid',
        cover_foot='Assembly booklet · draft 2',
        # step header tags
        tag_bench='Bench test',
        tag_body='Into the body',
        # read this first
        read_title='Read this first',
        read_adults='Soldering and hot glue: adults only',
        read_kids='Kids: never alone!',
        read_usb=('Never use the board’s USB', 'and the back USB together'),
        read_pin1=('Wire 1 is on the RESET side.', 'Backwards can fry the board.'),
        need='You need',
        need_iron='soldering iron + solder',
        need_driver='Phillips screwdriver',
        need_glue='hot glue gun',
        need_meter=('multimeter', '(to check + and −)'),
        need_tape='heat-shrink or electrical tape',
        need_ruler='ruler or calipers',
        # parts to print
        print_title='Parts to print',
        print_parts=('Body · brown · about 116 g', 'Face ring · 3 g', 'Bottom lid · 25 g'),
        print_note='<b>Print:</b> PLA, 0.2 mm layers, 3 walls, 15% infill. A: base down, supports only from '
                   'the plate, 5 mm brim. B front face down, C flat side down, no supports. <b>First</b> '
                   'print the face test slice <i>{face_test}</i> (8 g): check that the display board and B fit. '
                   'Files are in <i>hardware/print</i>; weights are estimates.',
        # electronics and screws
        elec_title='Electronics and screws',
        elec_parts=('Display board', 'Thin 12-wire cable', 'Microphone INMP441', 'Amp board MAX98357', 'Speaker Ø40',
                    'USB-C socket', 'Capacitor 470 µF', 'M3×10 screw', 'Jumper wires'),
        qty_set='1 set',
        elec_note='<b>6 screws:</b> 4 for the bottom lid, 2 for the USB socket.',
        # exploded view
        exploded_title='How it fits together',
        # circuit
        circuit_title='Circuit',
        c_board='DISPLAY BOARD',
        c_socket='12-pin socket',
        c_unused='not used',
        c_usb=('USB SOCKET', 'on the back'),
        c_mic='MIC',
        c_amp='AMP BOARD',
        c_speaker='speaker',
        circuit_note='Colors are for this booklet only. Your 12-wire cable may have other colors: <b>go by the '
                     'number</b>. The pin order on your parts may differ: <b>go by the printed name</b>. '
                     '● dot = soldered joint.',
        # 12-wire cable
        cable_title='The 12 wires: what goes where?',
        cable_battery=('battery socket', '(leave empty)'),
        cable_rows=('USB − · capacitor − · amp GND', 'USB + · capacitor + · amp VIN', 'unused, tape the end',
                    'unused, tape the end', 'mic GND and L/R', 'mic VDD', 'mic SCK', 'mic WS', 'mic SD', 'amp LRC',
                    'amp BCLK', 'amp DIN'),
        cable_note='<b>Check wire 1:</b> plug the cable into the board, set the multimeter to “beep”. '
                   'Touch the metal shell of the board’s USB: 1 and 5 beep, 12 doesn’t.',
        # multimeter
        meter_title='Meet the multimeter',
        meter_rows=(('Display', ('the reading shows here',)), ('V⎓ 20', ('V with a straight line:', 'all our checks use it')),
                    ('Dial', ('picks what to measure,', 'OFF when done')), ('Beep mode', ('are two points', 'connected?')),
                    ('VΩ socket', ('red lead goes here',)), ('COM socket', ('black lead, always here',)),
                    ('10A socket', ('we don’t use it',))),
        meter_note='Your multimeter may be labeled a bit differently: V⎓ is sometimes <b>DCV</b> or <b>V=</b>. '
                   'On an auto-ranging meter just pick V⎓, there is no 20 to look for. We don’t need V~ (wavy line) '
                   'or the A settings. Turn it <b>OFF</b> when done.',
        beep='beep',
        checks_title='Two multimeter checks',
        volt_title='Voltage: how many volts?',
        volt_reading='3.3 V',
        volt_steps=('Plug the board into USB.', 'Turn the dial to V⎓ 20.', 'Black probe: wire 1 (GND).',
                    'Red probe: wire to check.'),
        volt_minus=('A “−” means swapped probes:', 'no harm, just swap them.'),
        cont_title='Connected? Beep mode',
        cont_tips=('touch the tips:', 'a beep = it works'),
        cont_unplugged='Measure with the board UNPLUGGED.',
        cont_lines=('Connected: it beeps or shows near 0.', 'Not connected: it shows 1 or OL.',
                    'No beep on yours? Use ▶| or Ω 200.', 'Example: the USB’s metal shell and',
                    'wires 1 and 5 beep, 12 does not.'),
        cont_socket=('Don’t probe the tiny socket:', 'the tip touches two pins,', 'that’s a short circuit.'),
        cont_end=('Measure at the other end,', 'on the jumper’s metal.'),
        # bench drawings (shared by steps 2-6)
        b_board='board, back side',
        b_sound_hole='sound hole',
        b_amp='amp board',
        b_speaker='speaker',
        b_tape='tape: not used',
        b_laptop='laptop',
        b_33='3.3 V',
        b_to5='→ 5 V',
        b_to33='→ 3.3 V',
        b_front='front',
        # step 1
        s1_title='Solder',
        mic='Microphone',
        amp='Amp board',
        sound='sound',
        right='right',
        wrong='wrong',
        s1_mic_pins=('Pins on the side', 'with the metal can.'),
        s1_mic_hole=('The sound hole is on', 'the other side, open.'),
        sound_hole='sound hole',
        s1_amp_pins='Solder the 7 pins',
        s1_amp_wires=('Two wires into + and −,', 'either way round.'),
        s1_amp_gnd='Keep speaker wires off GND!',
        s1_note='First solder pins onto the two small boards. <b>Mic:</b> pins go on the side with the metal can; '
                'the other way round, the sound hole faces the breadboard and Poo can’t hear. <b>Amp board:</b> '
                'solder the 7 pins, screw the two speaker wires into the terminal. Then put each board on its own '
                'mini breadboard.',
        s2_title='Plug in the 12-wire cable',
        s2_note='Plug the cable into the socket on the back of the board; it only fits one way, don’t force it. '
                '<b>Wire 1 is on the RESET side.</b> Count the ends from 1, your cable’s colors may differ. '
                '3 (RESET) and 4 (BOOT) go nowhere: tape their ends.',
        s3_title='Measure before wiring',
        s3_note='Plug the board into a computer by USB, set the multimeter to <b>V⎓ 20</b> (pages {a}–{b}). '
                'Black probe on 1, red on 6: <b>3.3 V</b>. Move red to 2: <b>about 5 V</b>. Seen both? Unplug the '
                'USB. Other values? Stop, the cable may be backwards.',
        s4_title='Wire the mic',
        s4_note='5 → GND, 6 → VDD, 7 → SCK, 8 → WS, 9 → SD. Join the mic’s L/R pin to GND with a short jumper. '
                '<b>Never give the mic 5 V</b>, only 3.3 V. Keep the board unplugged while wiring.',
        s5_title='Wire the amp board',
        s5_note='1 → GND, 2 → VIN: these two carry the power and go around the other wires. 10 → LRC, '
                '11 → BCLK, 12 → DIN. GAIN and SD stay empty.',
        s6_title='Plug in and listen',
        s6_note='Plug the board into the computer <b>only by its own USB-C</b>; the back USB socket isn’t there yet. '
                'Flash the firmware. A short tune plays at start-up and Poo’s face appears; when you talk, the green '
                'ring around the edge grows. Hold the screen and talk: let go and Poo repeats what you said.',
        s7_title='Solder the power',
        s7_gnd_node='GND junction',
        s7_5v_node='5V junction',
        s7_rows=(('wire 1', '→ display board'), ('GND', '→ amp board'), ('VIN', '→ amp board'),
                 ('wire 2', '→ display board')),
        s7_note='After the bench test, take wires 1 and 2 off the amp board. 4 ends meet at each junction. '
                'The capacitor’s <b>striped leg is minus</b> and goes to GND. Cover each junction with heat-shrink '
                'after soldering. Leave the USB wires <b>15 cm</b> long.',
        s8_title='Wire the mic and amp',
        s8_lr=('L/R and GND join,', 'both go to wire 5.'),
        s8_empty='GAIN and SD stay empty.',
        s8_nodes='GND and 5V: from step 7.',
        s8_note='Same connections as on the bench, but no breadboards: take the boards off and push the female '
                'jumper ends straight onto the pins. GND and 5V come from the junctions in step 7. Make the mic '
                'wires at least 15 cm long.',
        s9_title='Test with the back USB',
        s9_unplugged='Board NOT connected yet',
        s9_then='Then connect the board:<br>face shows, Poo talks',
        s9_note='<b>a)</b> Power the back USB. Measure on the amp board pins, red probe on VIN, black on GND: you '
                'should see <b>+5 V</b>. A minus means the USB wires are swapped, fix them. <b>b)</b> Unplug, plug '
                'the 12-wire cable into the board, power it again: tune, face and green ring, like on the bench.',
        s10_title='Glue the mic in place',
        s10_note='The body is drawn cut open here. Push the mic in through the face opening into the round pocket '
                 'in the ceiling: <b>flat side up, pins down</b>. Hot-glue around its edge. <b>Keep glue out of the '
                 'small hole in the middle</b>, or Poo goes deaf.',
        s11_title='Fit the face',
        s11_note='Plug the 12-wire cable into the board and feed its end in through the hole. Seat the board with '
                 'its <b>USB port facing down</b>. Then press the ring’s 4 pins into the holes. If loose, add a drop '
                 'of glue to each pin.',
        s12_title='Fit the back USB socket',
        s12_note='Feed its wires in through the hole first. Put the socket into its slot <b>from the outside</b> and '
                 'fix it with 2 screws. Now all the wires should hang out of the bottom of the body.',
        s13_title='Speaker and amp board into the lid',
        s13_note='Speaker <b>sound side down</b>, facing the holes. Hot-glue around its edge. Stick the amp board '
                 'into its frame with double-sided tape.',
        s14_title='Close it',
        s14_note='Turn Poo upside down onto a towel. Tuck the wires in, seat the lid and tighten the 4 screws. '
                 '<b>Not too tight</b>, the plastic cracks. If the lid won’t close, a wire is pinched.',
        done_title='Done!',
        done_say='“Hey Poo!”',
        done_note='<b>Before printing, measure these on your own parts.</b> These sizes are guesses; if yours '
                  'differ, adjust the CAD model:',
        done_rows=(('USB socket: distance between screw holes', 'assumed 18 mm'),
                   ('USB socket: screw hole diameter', 'assumed 3.2 mm'),
                   ('Amp board: width × length', 'assumed 18 × 19 mm'),
                   ('Mic: diameter', 'assumed 14 mm'),
                   ('Speaker: diameter × height', 'listed 40 × 20 mm')),
    ),
    'tr': dict(
        title='Poo montaj kitapçığı',
        cover_sub='Çocuğunuzun konuşan arkadaşı',
        cover_foot='Montaj kitapçığı · taslak 2',
        tag_bench='Masa testi',
        tag_body='Gövdeye yerleştir',
        read_title='Önce oku',
        read_adults='Lehim ve sıcak silikon: yetişkin işi',
        read_kids='Çocuk tek başına yapmasın',
        read_usb=('Kartın kendi USB’si ile arkadaki', 'USB’yi aynı anda takma'),
        read_pin1=('1 numara RESET düğmesi tarafında.', 'Ters bağlarsan kart yanabilir.'),
        need='Gerekenler',
        need_iron='havya + lehim',
        need_driver='yıldız tornavida',
        need_glue='sıcak silikon',
        need_meter=('multimetre', '(artı-eksi kontrolü için)'),
        need_tape='makaron veya izole bant',
        need_ruler='cetvel ya da kumpas',
        print_title='Basılacak parçalar',
        print_parts=('Gövde · kahverengi · yaklaşık 116 g', 'Yüz halkası · 3 g', 'Alt kapak · 25 g'),
        print_note='<b>Baskı:</b> PLA, 0,2 mm katman, 3 duvar, %15 dolgu. A tabanı aşağıda, destek yalnızca tablaya '
                   'değen, 5 mm brim. B ön yüzü, C düz yüzü tablada, desteksiz. <b>Önce</b> <i>{face_test}</i> '
                   'dilimini bas (8 g): ekran kartı ve B oturuyor mu dene. Dosyalar <i>hardware/print</i> klasöründe, '
                   'ağırlıklar tahmin.',
        elec_title='Elektronik ve vidalar',
        elec_parts=('Ekran kartı', '12’li ince kablo', 'Mikrofon INMP441', 'Ses kartı MAX98357', 'Hoparlör Ø40',
                    'USB-C soket', 'Kondansatör 470 µF', 'M3×10 vida', 'Jumper kablo'),
        qty_set='1 takım',
        elec_note='<b>Vida 6 tane:</b> 4’ü alt kapağa, 2’si USB soketine.',
        exploded_title='Nasıl bir araya geliyor?',
        circuit_title='Devre',
        c_board='EKRAN KARTI',
        c_socket='12 pinli soket',
        c_unused='boş kalacak',
        c_usb=('USB-C SOKET', 'arkada'),
        c_mic='MİKROFON',
        c_amp='SES KARTI',
        c_speaker='hoparlör',
        circuit_note='Renkler bu kitapçık içindir. 12’li kablonun renkleri farklı olabilir, <b>numaraya bak</b>. '
                     'Parçaların üzerindeki pin sırası değişebilir, <b>yazan ada bak</b>. ● nokta = lehimle birleşen yer.',
        cable_title='12’li kablo: hangi tel nereye?',
        cable_battery=('pil soketi', '(boş kalacak)'),
        cable_rows=('USB − · kondansatör − · ses kartı GND', 'USB + · kondansatör + · ses kartı VIN',
                    'boş, ucunu bantla', 'boş, ucunu bantla', 'mikrofon GND ve L/R', 'mikrofon VDD', 'mikrofon SCK',
                    'mikrofon WS', 'mikrofon SD', 'ses kartı LRC', 'ses kartı BCLK', 'ses kartı DIN'),
        cable_note='<b>1 numaradan emin ol:</b> kabloyu karta tak, multimetreyi “öten” konuma al. Kartın USB’sinin '
                   'metal kabuğuna dokununca 1 ve 5 öter, 12 ötmez.',
        meter_title='Multimetreyi tanı',
        meter_rows=(('Ekran', ('ölçtüğün sayı burada',)), ('V⎓ 20', ('düz çizgili V:', 'bütün ölçümler bunda')),
                    ('Döner düğme', ('ne ölçeceğini seçer,', 'iş bitince OFF')), ('Öten konum', ('iki nokta birbirine', 'bağlı mı?')),
                    ('VΩ soketi', ('kırmızı kablo burada',)), ('COM soketi', ('siyah kablo hep burada',)),
                    ('10A soketi', ('kullanmıyoruz',))),
        meter_note='Senin multimetrende yazılar biraz farklı olabilir: V⎓ bazen <b>DCV</b> ya da <b>V=</b> diye yazar. '
                   'Otomatik aralıklı modelde sadece V⎓’yi seçmen yeter, 20’yi aramazsın. V~ (dalgalı çizgi) ve A '
                   'bölgeleri bize lazım değil. İş bitince <b>OFF</b>.',
        beep='bip',
        checks_title='Multimetreyle iki ölçüm',
        volt_title='Gerilim: kaç volt?',
        volt_reading='3,3 V',
        volt_steps=('Kartı USB’ye tak.', 'Düğmeyi V⎓ 20’ye çevir.', 'Siyah uç: 1 numara (GND).', 'Kırmızı uç: ölçeceğin tel.'),
        volt_minus=('Başta “−” varsa uçlar ters:', 'sorun değil, yer değiştir.'),
        cont_title='Bağlantı var mı: öten konum',
        cont_tips=('uçları değdir:', 'öterse çalışıyor'),
        cont_unplugged='Kart USB’de DEĞİLKEN ölç.',
        cont_lines=('Bağlıysa öter ya da 0’a yakın yazar.', 'Bağlı değilse 1 ya da OL yazar.',
                    'Ötmeyen modelde ▶| ya da Ω 200’ü kullan.', 'Örnek: USB’nin metal kabuğu ile 1 ve 5',
                    'numara öter, 12 ötmez.'),
        cont_socket=('Minik sokette ölçme:', 'uç iki pine birden değer,', 'kısa devre olur.'),
        cont_end=('Telin öbür ucunda,', 'jumper’ın metalinde ölç.'),
        b_board='kart, arka yüz',
        b_sound_hole='ses deliği',
        b_amp='ses kartı',
        b_speaker='hoparlör',
        b_tape='bant: boş kalır',
        b_laptop='laptop',
        b_33='3,3 V',
        b_to5='→ 5 V',
        b_to33='→ 3,3 V',
        b_front='ön yüz',
        s1_title='Lehimle',
        mic='Mikrofon',
        amp='Ses kartı',
        sound='ses',
        right='doğru',
        wrong='yanlış',
        s1_mic_pins=('Pinler teneke kutunun', 'olduğu yüze.'),
        s1_mic_hole=('Ses deliği öbür yüzde,', 'açıkta kalır.'),
        sound_hole='ses deliği',
        s1_amp_pins='7’li pini lehimle',
        s1_amp_wires=('İki tel + ve − yuvaya,', 'yönü fark etmez.'),
        s1_amp_gnd='Hoparlör teli GND’ye değmesin!',
        s1_note='Önce iki küçük kartın pinlerini lehimle. <b>Mikrofon:</b> pinler teneke kutunun olduğu yüze; ters '
                'lehimlersen ses deliği breadboard’a bakar, Poo duymaz. <b>Ses kartı:</b> 7’li pini lehimle, '
                'hoparlörün iki telini vidalı yuvaya bağla. Sonra ikisini ayrı mini breadboard’lara tak.',
        s2_title='12’li kabloyu tak',
        s2_note='Kabloyu kartın arkasındaki sokete tak; tek yönde girer, zorlama. <b>1 numara RESET tarafında.</b> '
                'Uçları 1’den başlayarak say, senin kablonun renkleri farklı olabilir. 3 (RESET) ve 4 (BOOT) hiçbir '
                'yere gitmez: uçlarını bantla.',
        s3_title='Bağlamadan önce ölç',
        s3_note='Kartı USB ile bilgisayara tak, multimetreyi <b>V⎓ 20</b>’ye al (sayfa {a}–{b}). Siyah uç 1’e, '
                'kırmızı uç 6’ya: <b>3,3 V</b>. Kırmızıyı 2’ye götür: <b>yaklaşık 5 V</b>. Gördüysen USB’yi çıkar. '
                'Değerler farklıysa dur, kablo ters olabilir.',
        s4_title='Mikrofonu bağla',
        s4_note='5 → GND, 6 → VDD, 7 → SCK, 8 → WS, 9 → SD. Mikrofonun L/R pinini kısa bir jumper’la GND’ye bağla. '
                '<b>Mikrofona 5 V verme</b>, yalnızca 3,3 V. Bağlarken kart USB’ye takılı olmasın.',
        s5_title='Ses kartını bağla',
        s5_note='1 → GND, 2 → VIN: bu ikisi gücü taşır, öbür tellerin etrafından dolaşır. 10 → LRC, 11 → BCLK, '
                '12 → DIN. GAIN ve SD boş kalır.',
        s6_title='Tak ve dinle',
        s6_note='Kartı <b>yalnızca kendi USB-C’sinden</b> bilgisayara tak; arkadaki USB soketi daha yok. Yazılımı '
                'yükle. Açılışta kısa bir melodi çalar, ekranda Poo’nun yüzü çıkar; konuşunca kenardaki yeşil halka '
                'büyür. Ekrana basılı tutup konuş: bırakınca Poo söylediğini tekrar eder.',
        s7_title='Gücü lehimle',
        s7_gnd_node='GND düğümü',
        s7_5v_node='5V düğümü',
        s7_rows=(('1 numaralı tel', '→ ekran kartı'), ('GND', '→ ses kartı'), ('VIN', '→ ses kartı'),
                 ('2 numaralı tel', '→ ekran kartı')),
        s7_note='Masa testi bitince 1 ve 2 numaralı telleri ses kartından çıkar. Her düğümde 4 uç birleşir. '
                'Kondansatörün <b>çizgili bacağı eksi</b>, GND’ye gider. Lehimden sonra her düğümü makaronla kapat. '
                'USB kablolarını <b>15 cm</b> bırak.',
        s8_title='Mikrofonu ve sesi bağla',
        s8_lr=('L/R ile GND birleşir,', 'ikisi birden 5 numaraya.'),
        s8_empty='GAIN ve SD boş kalır.',
        s8_nodes='GND ve 5V: 7. adımdaki düğümler.',
        s8_note='Masadaki bağlantıların aynısı, bu kez breadboard yok: kartları breadboard’dan çıkar, dişi jumper '
                'uçlarını doğrudan pinlere geçir. GND ve 5V, 7. adımdaki düğümlerden gelir. Mikrofon telleri en az '
                '15 cm olsun.',
        s9_title='Arkadaki USB ile dene',
        s9_unplugged='Kart takılı DEĞİLKEN ölç',
        s9_then='Sonra kartı tak: yüz görünmeli,<br>Poo konuşmalı',
        s9_note='<b>a)</b> Arkadaki USB’ye güç ver. Ses kartının pinlerinde ölç: kırmızı uç VIN’de, siyah uç GND’de '
                'iken <b>+5 V</b> görmelisin. Eksi çıkarsa USB telleri ters, düzelt. <b>b)</b> USB’yi çek, 12’li '
                'kabloyu karta tak, tekrar güç ver: masadaki gibi melodi, yüz ve yeşil halka gelmeli.',
        s10_title='Mikrofonu yerine yapıştır',
        s10_note='Gövde burada kesik çizildi. Mikrofonu yüz deliğinden sok, tavandaki yuvarlak yuvaya koy: <b>düz '
                 'yüzü yukarı, pinleri aşağı</b>. Kenarına sıcak silikon sür. <b>Ortadaki küçük deliğe silikon '
                 'kaçırma</b>, Poo sağır olur.',
        s11_title='Yüzü tak',
        s11_note='12’li kabloyu karta tak, ucunu delikten içeri geçir. Kartı <b>USB ağzı aşağıda</b> olacak şekilde '
                 'oturt. Sonra halkanın 4 pimini deliklere bastır. Gevşekse pimlere birer damla yapıştırıcı sür.',
        s12_title='USB soketini arkaya tak',
        s12_note='Önce tellerini delikten içeri geçir. Soketi <b>dışarıdan</b> yuvasına koy, 2 vidayla sık. Artık '
                 'bütün teller gövdenin altından sarkıyor olmalı.',
        s13_title='Hoparlörü ve ses kartını kapağa yerleştir',
        s13_note='Hoparlörün <b>ses çıkan yüzü aşağı</b>, deliklere baksın. Kenarına sıcak silikon sür. Ses kartını '
                 'çerçevesine çift taraflı bantla yapıştır.',
        s14_title='Kapat',
        s14_note='Poo’yu ters çevir, altına havlu koy. Kabloları içeri topla, kapağı oturt, 4 vidayı sık. <b>Çok '
                 'sıkma</b>, plastik çatlar. Kapak kapanmıyorsa araya kablo sıkışmıştır.',
        done_title='Bitti!',
        done_say='“Hey Poo!”',
        done_note='<b>Baskıdan önce bunları kendi parçanda ölç.</b> Bu ölçüler tahmin; seninkiler farklıysa CAD '
                  'modelini düzelt:',
        done_rows=(('USB soketi: iki vida deliğinin arası', 'varsayım 18 mm'),
                   ('USB soketi: vida deliği çapı', 'varsayım 3,2 mm'),
                   ('Ses kartı: en × boy', 'varsayım 18 × 19 mm'),
                   ('Mikrofon: çap', 'varsayım 14 mm'),
                   ('Hoparlör: çap × yükseklik', 'ilan 40 × 20 mm')),
    ),
}

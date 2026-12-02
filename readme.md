Scritto per [HD44780U](https://cdn.sparkfun.com/assets/9/5/f/7/b/HD44780.pdf)@AA0.<br>
Ha un parser per convertire svariate virgolette tipografiche in apostrofi affinché vengano visualizzate correttamente, ci sono poi glifi custom extra (>/glyphs.h) comprendenti vocali accentate maiuscole/minuscole ed il simbolo dell'euro. Qualsiasi altro carattere non ascii standard, non presente nella rom, o non personalizzato verrà sostituito con un punto interrogativo.


Su [busyboy.it/esp32](https://busyboy.it/esp32) è possibile mandare mqtt al mio display, ovviamente fin tanto che è connesso: <br>
<img width="300" height="300" alt="photo_5796162012562790036_y" src="https://github.com/user-attachments/assets/0fd9ad74-292f-4a06-95c0-4e5891aab09f" />
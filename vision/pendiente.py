"""Guarda siempre el ultimo cuadro y lo entrega como maximo cada INTERVALO."""
import threading
INTERVALO=.25  # CAMBIABLE: mas alto = menos CPU, mas demora

class Pendiente:
    def __init__(self):
        self.lock=threading.Lock();self.item=None;self.ultimo=float("-inf")
    def poner(self,buf,at):
        with self.lock:self.item=(buf,at)
    def tomar(self,now):
        with self.lock:
            if self.item is None or now-self.ultimo<INTERVALO:return None
            item,self.item=self.item,None;self.ultimo=now
            return item

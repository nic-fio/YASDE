package it.yasde;

/**
 * Decide che cosa fa il pannello per le chiamate (PURA: nessuna API di Android, si prova su JVM).
 * Stato della chiamata come TelephonyManager.getCallState(): 0 libera, 1 squilla, 2 in conversazione.
 *
 * Regola (docs/protocollo.md 2.9): una chiamata che comincia SENZA squillo (0 -> 2) mentre il pannello e'
 * spento da noi e' «fatta da YASDE»: il pannello non si riaccende e lo spegnimento chiesto dal PC non e'
 * rifiutato. Ogni chiamata che squilla (1), o che comincia a pannello acceso, e' «protetta»: il pannello si
 * accende e, finche' dura (anche dopo la risposta), lo spegnimento e' rifiutato. Uno squillo durante una
 * chiamata fatta da YASDE la rende protetta. Un squillo piu' corto del periodo di controllo non si vede:
 * vale come chiamata fatta da YASDE.
 *
 * Non e' thread-safe: chi la usa la chiama sotto il proprio lock.
 */
final class ChiamataPannello {
    /** Che cosa fare dopo una lettura. */
    static final class Esito {
        /** La chiamata e' protetta ORA e il pannello e' spento: va riacceso (motivo «chiamata»), qualunque fosse lo stato prima. */
        final boolean riaccendi;
        /** Una chiamata protetta e' cominciata in questa lettura: se il pannello e' gia' acceso e' «in mano» (motivo «chiamata»). */
        final boolean iniziaProtetta;
        /** E' finita una chiamata (protetta o fatta da YASDE). */
        final boolean finita;
        /** Va mandato l'evento di fine chiamata: no per una chiamata fatta da YASDE con il pannello rimasto spento. */
        final boolean eventoFine;

        Esito(boolean riaccendi, boolean iniziaProtetta, boolean finita, boolean eventoFine) {
            this.riaccendi = riaccendi;
            this.iniziaProtetta = iniziaProtetta;
            this.finita = finita;
            this.eventoFine = eventoFine;
        }
    }

    private static final Esito NIENTE = new Esito(false, false, false, false);

    private int precedente; // ultimo stato letto: 0, 1 o 2
    private boolean daYasde; // la chiamata in corso (stato 2) e' fatta da YASDE

    /**
     * Una lettura valida dello stato della chiamata, con il pannello com'e' ORA. Una lettura illeggibile NON si
     * passa: lo stato non cambia. Si chiama sia dal controllo periodico sia da spegni() (sotto la stessa
     * serratura): chi legge lo stato per primo registra le transizioni (e il loro evento), l'altro non le rivede.
     * A livello: se una chiamata protetta e' in corso e il pannello e' spento, si riaccende (a ogni lettura, finche'
     * non e' acceso), anche se la lettura precedente non ha visto lo stato libero tra una chiamata e l'altra.
     */
    Esito aggiorna(int stato, boolean spento) {
        if (stato < 0 || stato > 2) stato = 0;
        boolean eraProtetta = protetta();
        boolean eraAttiva = precedente != 0;
        boolean eraDaYasde = daYasde;
        daYasde = nuovaDaYasde(stato, spento);
        precedente = stato;
        boolean oraProtetta = protetta();
        boolean riaccendi = oraProtetta && spento;
        boolean inizia = !eraProtetta && oraProtetta;
        if (eraAttiva && stato == 0) return new Esito(false, false, true, !(eraDaYasde && spento));
        if (riaccendi || inizia) return new Esito(riaccendi, inizia, false, false);
        return NIENTE;
    }

    /** Lo spegnimento chiesto dal PC e' ammesso? Si chiede DOPO aver dato alla macchina lo stato letto ora. */
    boolean spegnereAmmesso() {
        return !protetta();
    }

    private boolean protetta() {
        return precedente == 1 || (precedente == 2 && !daYasde);
    }

    private boolean nuovaDaYasde(int stato, boolean spento) {
        if (stato != 2) return false;
        if (precedente == 2) return daYasde;
        return precedente == 0 && spento; // 0 -> 2 senza squillo a pannello spento; da 1 mai
    }
}

import { Injectable } from '@angular/core';
import {
  faDoorOpen,
  faHandshakeSimple,
} from '@fortawesome/free-solid-svg-icons';
import { Subject } from 'rxjs';
import { PopupNotification } from '../models/popup-notification';
import { Sound, SoundService } from './sound.service';

@Injectable({
  providedIn: 'root',
})
export class PopupNotificationService {
  private message = new Subject<PopupNotification>();
  public message$ = this.message.asObservable();
  private messagesCleared = new Subject<void>();
  public messagesCleared$ = this.messagesCleared.asObservable();
  private messageRemoved = new Subject<string>();
  public messageRemoved$ = this.messageRemoved.asObservable();

  constructor(private readonly soundService: SoundService) {}

  public addMessage(notification: PopupNotification) {
    this.message.next(notification);
    this.soundService.play(Sound.Focus);
  }

  public addPartyInvite(from: string, callback: () => void) {
    this.addMessage({
      messageKey: 'SERVICE.PLAYER_LIST.PARTY_INVITE',
      messageParams: { from },
      icon: faHandshakeSimple,
      duration: 30000,
      actions: [
        {
          nameKey: 'COMPONENT.NOTIFICATIONS.ACCEPT',
          callback,
        },
      ],
    });
  }

  public addPartyTransition(
    transitionId: number,
    target: string,
    isInitiator: boolean,
    approve: () => void,
    reject: () => void,
  ) {
    this.addMessage({
      id: `party-transition-${transitionId}`,
      messageKey: isInitiator
        ? 'SERVICE.PARTY_TRANSITION.WAITING'
        : 'SERVICE.PARTY_TRANSITION.PROPOSAL',
      messageParams: { target },
      icon: faDoorOpen,
      duration: 20000,
      actions: isInitiator
        ? []
        : [
            {
              nameKey: 'COMPONENT.NOTIFICATIONS.ACCEPT',
              callback: approve,
            },
            {
              nameKey: 'COMPONENT.NOTIFICATIONS.DECLINE',
              callback: reject,
            },
          ],
    });
  }

  public clearMessages() {
    this.messagesCleared.next();
  }

  public removePartyTransition(transitionId: number) {
    this.messageRemoved.next(`party-transition-${transitionId}`);
  }
}

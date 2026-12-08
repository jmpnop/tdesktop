#!/usr/bin/env python3
# Read-only Host API round trips over the Tlgrm bridge socket: python3 tools/host_api_smoke.py [--watch SECONDS --expect-kind storyExpiring]

import argparse
import json
import os
import socket
import sys


class Bridge:
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.sock.settimeout(60)
        self.buffer = b''
        self.next_id = 0

    def call(self, method, params=None):
        self.next_id += 1
        request = {'jsonrpc': '2.0', 'id': self.next_id, 'method': method, 'params': params or {}}
        self.sock.sendall(json.dumps(request).encode() + b'\n')
        while True:
            while b'\n' not in self.buffer:
                chunk = self.sock.recv(1 << 20)
                if not chunk:
                    raise RuntimeError('bridge closed the connection')
                self.buffer += chunk
            line, self.buffer = self.buffer.split(b'\n', 1)
            response = json.loads(line)
            if response.get('id') == self.next_id:
                return response


class Run:
    def __init__(self, bridge):
        self.bridge = bridge
        self.failed = 0
        self.passed = 0

    def expect(self, name, method, params, check):
        response = self.bridge.call(method, params)
        try:
            ok = check(response)
        except (KeyError, TypeError, IndexError):
            ok = False
        if ok:
            self.passed += 1
            print('PASS', name)
        else:
            self.failed += 1
            print('FAIL', name, json.dumps(response)[:600])
        return response


def result(response):
    return response['result']


def error_name(response):
    return response['error']['message']


def watch(bridge, subscription, seconds):
    import time
    seen = set()
    cursor = '0'
    deadline = time.time() + seconds
    while time.time() < deadline:
        timeout = int(min(30, max(1, deadline - time.time())) * 1000)
        response = bridge.call('host.events.poll',
            {'subscription': subscription, 'cursor': cursor, 'timeout_ms': timeout})
        if 'result' not in response:
            print('WATCH poll failed', json.dumps(response)[:300])
            break
        for event in result(response)['events']:
            seen.add(event['kind'])
            print('EVENT', json.dumps(event, ensure_ascii=False)[:400])
        cursor = result(response)['cursor']
    return seen


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--socket', default='/tmp/tlgrm_mcp.sock')
    parser.add_argument('--token-file', default=None)
    parser.add_argument('--download', nargs=2, metavar=('PEER', 'MSG_ID'))
    parser.add_argument('--download-dir', default=None)
    parser.add_argument('--watch', type=int, default=0, metavar='SECONDS')
    parser.add_argument('--expect-kind', action='append', default=[])
    parser.add_argument('--vault-sign', action='store_true')
    args = parser.parse_args()
    token_file = args.token_file or os.path.join(os.path.dirname(args.socket), 'auth_token')
    token = open(token_file).read().strip()

    bridge = Bridge(args.socket)
    run = Run(bridge)
    run.expect('initialize', 'initialize', {'auth_token': token}, lambda r: 'error' not in r)

    me = run.expect('session.whoami', 'host.session.whoami', {},
        lambda r: result(r)['account'] and result(r)['user_id'].isdigit())
    run.expect('session.state', 'host.session.state', {},
        lambda r: result(r)['logged_in'] and result(r)['tools_account'] == result(r)['account'])
    run.expect('session.accounts', 'host.session.accounts', {},
        lambda r: any(a['active'] for a in result(r)['accounts']))

    run.expect('invoke updates.getState', 'host.invoke',
        {'method': 'updates.getState', 'params': {}},
        lambda r: result(r)['result']['_'] == 'updates.state')
    run.expect('invoke messages.getHistory (Saved Messages, 1)', 'host.invoke',
        {'method': 'messages.getHistory', 'params': {
            'peer': {'_': 'inputPeerSelf'}, 'offset_id': 0, 'offset_date': 0,
            'add_offset': 0, 'limit': 1, 'max_id': 0, 'min_id': 0, 'hash': '0'}},
        lambda r: result(r)['result']['_'].startswith('messages.'))
    run.expect('invoke users.getUsers ids are strings', 'host.invoke',
        {'method': 'users.getUsers', 'params': {'id': [{'_': 'inputUserSelf'}]}},
        lambda r: result(r)['result'][0]['id'] == result(me)['user_id'])
    run.expect('invoke rpc error keeps code and type', 'host.invoke',
        {'method': 'contacts.resolveUsername', 'params': {'username': 'a'}},
        lambda r: r['error']['data']['rpc_code'] == 400 and r['error']['data']['rpc_type'])
    run.expect('invoke unknown method is -32602', 'host.invoke',
        {'method': 'messages.noSuchMethod', 'params': {}},
        lambda r: r['error']['code'] == -32602)
    run.expect('invoke bad field is named', 'host.invoke',
        {'method': 'messages.getHistory', 'params': {'peer': {'_': 'inputPeerSelf'}}},
        lambda r: r['error']['code'] == -32602 and 'offset_id' in r['error']['message'])
    run.expect('invoke forbidden method is refused', 'host.invoke',
        {'method': 'upload.getFile', 'params': {}},
        lambda r: error_name(r) == 'forbidden_method')

    run.expect('session.waitOnline', 'host.session.waitOnline', {'timeout_ms': 5000},
        lambda r: result(r)['online'] is True)

    dialogs = run.expect('model.dialogs', 'host.model.dialogs', {'limit': 5},
        lambda r: len(result(r)['dialogs']) > 0 and result(r)['dialogs'][0]['peer'].isdigit())
    peer = result(dialogs)['dialogs'][0]['peer'] if 'result' in dialogs else None
    run.expect('model.peer has input_peer', 'host.model.peer', {'peer': peer},
        lambda r: result(r)['input_peer']['_'].startswith('inputPeer'))
    history = run.expect('model.history', 'host.model.history', {'peer': peer, 'limit': 3},
        lambda r: isinstance(result(r)['messages'], list))
    messages = result(history)['messages'] if 'result' in history else []
    if messages:
        run.expect('model.message', 'host.model.message', {'peer': peer, 'id': messages[0]['id']},
            lambda r: result(r)['id'] == messages[0]['id'])
    run.expect('model.peer unknown is -32602', 'host.model.peer', {'peer': '1'},
        lambda r: r['error']['code'] == -32602)

    run.expect('events.subscribe unknown kind is -32602', 'host.events.subscribe',
        {'kinds': ['nope']}, lambda r: r['error']['code'] == -32602)
    kinds = ['newMessage', 'edit', 'delete', 'mediaExpiring', 'storyExpiring', 'unreadChanged',
        'accountChanged', 'downloadProgress']
    events = run.expect('events.subscribe all kinds', 'host.events.subscribe', {'kinds': kinds},
        lambda r: result(r)['cursor'] == '0' and len(result(r)['kinds']) == len(kinds))
    if 'result' in events:
        subscription = result(events)['subscription']
        run.expect('events.poll empty returns at once', 'host.events.poll',
            {'subscription': subscription, 'cursor': '0', 'timeout_ms': 0},
            lambda r: isinstance(result(r)['events'], list) and 'cursor' in result(r))
        run.expect('events.poll bad cursor is -32602', 'host.events.poll',
            {'subscription': subscription, 'cursor': '999999'},
            lambda r: r['error']['code'] == -32602)
        seen = watch(bridge, subscription, args.watch) if args.watch else set()
        for kind in args.expect_kind:
            if kind in seen:
                run.passed += 1
                print('PASS', 'event', kind, 'delivered')
            else:
                run.failed += 1
                print('FAIL', 'event', kind, 'not delivered within', args.watch, 's')
        run.expect('events.unsubscribe', 'host.events.unsubscribe', {'subscription': subscription},
            lambda r: result(r)['subscription'] == subscription)

    listed = run.expect('settings.list', 'host.settings.list', {},
        lambda r: all({'key', 'type', 'value'} <= set(row) for row in result(r)['settings']))
    if 'result' in listed and result(listed)['settings']:
        row = result(listed)['settings'][0]
        run.expect('settings.get', 'host.settings.get', {'key': row['key']},
            lambda r: result(r)['value'] == row['value'])
        run.expect('settings.set same value round-trips', 'host.settings.set',
            {'key': row['key'], 'value': row['value']},
            lambda r: result(r)['value'] == row['value'])
        run.expect('settings.set out of range is -32602', 'host.settings.set',
            {'key': row['key'], 'value': row['max'] + 1}, lambda r: r['error']['code'] == -32602)
    run.expect('settings.get unknown key is -32602', 'host.settings.get', {'key': 'nope'},
        lambda r: r['error']['code'] == -32602)
    run.expect('vault.addresses', 'host.vault.addresses', {},
        lambda r: result(r)['addresses'][0]['address'] if 'result' in r
            else error_name(r) == 'wallet_unavailable')
    run.expect('vault.signData bad payload is -32602', 'host.vault.signData',
        {'payload': {'type': 'raw'}}, lambda r: r['error']['code'] == -32602)
    run.expect('vault.send bad amount is -32602', 'host.vault.send',
        {'messages': [{'address': 'x', 'amount': '1.5'}]}, lambda r: r['error']['code'] == -32602)
    if args.vault_sign:
        print('vault.signData: confirm or decline the box in Tlgrm')
        bridge.sock.settimeout(600)
        run.expect('vault.signData answered', 'host.vault.signData',
            {'payload': {'type': 'text', 'text': 'host api smoke'}, 'description': 'smoke test'},
            lambda r: result(r)['signature'] if 'result' in r else error_name(r) == 'declined')

    if args.download:
        dl_peer, dl_msg = args.download
        target = args.download_dir or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'host_api_downloads')
        os.makedirs(target, exist_ok=True)
        sub = run.expect('events.subscribe downloadProgress', 'host.events.subscribe',
            {'kinds': ['downloadProgress']},
            lambda r: 'subscription' in result(r))
        run.expect('files.download', 'host.files.download',
            {'peer': dl_peer, 'msg_id': int(dl_msg), 'dest_dir': os.path.abspath(target)},
            lambda r: result(r)['job'] and result(r)['path'])
        run.expect('files.path', 'host.files.path', {'peer': dl_peer, 'msg_id': int(dl_msg)},
            lambda r: 'path' in result(r))
        run.expect('files.thumb', 'host.files.thumb', {'peer': dl_peer, 'msg_id': int(dl_msg)},
            lambda r: os.path.exists(result(r)['path']) or r['error']['message'] == 'no_thumbnail')
        if 'result' in sub:
            run.expect('downloadProgress delivered', 'host.events.poll',
                {'subscription': result(sub)['subscription'], 'cursor': '0', 'timeout_ms': 10000},
                lambda r: any(e['kind'] == 'downloadProgress' and e['account'] for e in result(r)['events']))

    print('host api smoke: %d passed, %d failed' % (run.passed, run.failed))
    return 1 if run.failed else 0


if __name__ == '__main__':
    sys.exit(main())

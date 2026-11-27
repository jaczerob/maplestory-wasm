Module.gameLoginTicket = async function (username, password) {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 15000);
    async function request(path, options = {}) {
        const response = await fetch(path, {
            ...options, credentials: 'same-origin', redirect: 'error', cache: 'no-store',
            signal: controller.signal
        });
        const result = await response.json();
        if (!response.ok) throw new Error(result.error?.message || 'Account service request failed.');
        return result;
    }
    try {
        if (password) {
            await request('/api/auth/password', {
                method: 'POST', headers: {'Content-Type': 'application/json'},
                body: JSON.stringify({username, password})
            });
        } else {
            const session = await request('/api/auth/session');
            if (!session.user?.username || (username && session.user.username.toLowerCase() !== username.toLowerCase()))
                throw new Error('Enter the password for the selected account.');
        }
        const {csrf_token} = await request('/api/auth/csrf');
        if (!csrf_token) throw new Error('Account service returned no CSRF token.');
        const result = await request('/api/play/tickets?protocol=kitty.game.v1', {
            method: 'POST', headers: {'X-CSRF-Token': csrf_token}
        });
        if (result.protocol !== 'kitty.game.v1' || result.websocket_path !== '/game/login' || !result.ticket)
            throw new Error('Game service returned an incompatible login ticket.');
        return result.ticket;
    } finally {
        clearTimeout(timeout);
    }
};


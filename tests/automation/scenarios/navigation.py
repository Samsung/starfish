FIXTURE = 'navigation/index.html'
def run(b, origin):
    b.call('click', b.find('link', 'Open destination'))
    b.call('wait', '#destination')
    b.find('heading', 'Destination reached')
    b.expect_text('#destination', 'Destination reached')

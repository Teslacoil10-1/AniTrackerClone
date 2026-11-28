import React from 'react';
import Card from './Card';
import './styles/grid.css';

const Grid = ({ animes }) => {
  return (
    <main className="weebGrid">
      {animes.map((anime) => (
        <Card key={anime.id} params={anime} />
      ))}
    </main>
  );
};

export default Grid;
